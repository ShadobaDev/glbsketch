/**
 * \file src/glb_reader.cpp
 * \brief Reads a GLB file into a scene: cgltf reads the format, this decides what is taken and trusts none of it.
 *
 * cgltf_validate() is not used: it adds up the file's offsets without minding that they may overflow, so a made file
 * passes it. Everything a byte is read by is checked here instead, by Reader::Values.
 *
 * SPDX-License-Identifier: MIT
 *
 * \author ShadobaDev <shadobadev@gmail.com>
 * \date 2026-12-25
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#include "glb_reader.hpp"

#include "vector_math.hpp"

#include "cgltf.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace glbsketch {

namespace {

using Reason = SceneError::Reason;

/// What parts a name from its version.
constexpr char k_versionMark = '@';

/// A triangle whose sides span less than this (square metres) has no size: a hundredth of a millimetre by itself.
constexpr float k_leastSpan = 1e-10f;

/// A corner's normal this near (a cosine) to its triangle's own belongs to a flat face, not to a round one.
constexpr float k_flat = 0.9999f;

/// A position or a normal is this many numbers.
constexpr std::size_t k_axes = 3;

/// Bytes are read as numbers this wide at most.
constexpr std::size_t k_widestNumber = alignof(float);

/// Extensions a file may require and still be read: they say nothing of where the triangles are, or cgltf applies them.
constexpr std::array<std::string_view, 5> k_readExtensions{
    "KHR_mesh_quantization", "KHR_texture_transform", "KHR_texture_basisu", "EXT_texture_webp", "EXT_texture_avif"};
constexpr std::string_view k_materialExtensions = "KHR_materials_";

[[noreturn]] void damaged(const std::string& how)
{
    throw SceneError(Reason::Damaged, "The file is damaged: " + how);
}

/// A node's place in the scene, as cgltf writes one: column by column.
using Matrix = std::array<float, 16>;

constexpr Matrix k_identity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

Matrix operator*(const Matrix& a, const Matrix& b)
{
    Matrix out{};
    for (std::size_t column = 0; column < 4; ++column)
        for (std::size_t row = 0; row < 4; ++row)
            for (std::size_t k = 0; k < 4; ++k)
                out[column * 4 + row] += a[k * 4 + row] * b[column * 4 + k];
    return out;
}

Vec3 column(const Matrix& m, std::size_t i)
{
    return {m[i * 4], m[i * 4 + 1], m[i * 4 + 2]};
}

/// From the file's axes (y up) to the scene's (z up).
Vec3 zUp(Vec3 v)
{
    return {v.x, -v.z, v.y};
}

bool isFinite(Vec3 v)
{
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

std::string trimmed(std::string_view s)
{
    constexpr std::string_view k_blank = " \t";
    const auto                 first   = s.find_first_not_of(k_blank);
    return first == s.npos ? std::string() : std::string(s.substr(first, s.find_last_not_of(k_blank) - first + 1));
}

class Reader {
public:
    Reader(std::span<const std::byte> glb, const Limits& limits) : m_limits(limits)
    {
        if (glb.size() > limits.bytes)
            throw SceneError(Reason::TooLarge, "The file is too large.");
        // cgltf reads numbers where they lie: the file's own alignment only holds from an aligned start.
        if (reinterpret_cast<std::uintptr_t>(glb.data()) % k_widestNumber != 0) {
            m_aligned.assign(glb.begin(), glb.end());
            glb = m_aligned;
        }
        cgltf_options options{};
        options.type           = cgltf_file_type_glb;
        cgltf_data*        raw = nullptr;
        const cgltf_result rc  = cgltf_parse(&options, glb.data(), glb.size(), &raw);
        m_file.reset(raw);
        switch (rc) {
        case cgltf_result_success: break;
        case cgltf_result_unknown_format:
        case cgltf_result_legacy_gltf: throw SceneError(Reason::NotGlb, "This is not a GLB 2.0 file.");
        case cgltf_result_out_of_memory: throw SceneError(Reason::TooLarge, "The file is too large for this computer's memory.");
        case cgltf_result_data_too_short: damaged("it ends too early.");
        default: damaged("its description cannot be read.");
        }
        checkRequirements();
    }

    SceneData read()
    {
        for (const Root& root : objectRoots())
            readObject(root);
        if (m_out.triangles.empty())
            throw SceneError(Reason::Empty, "There is nothing to draw in this file.");
        nameApart();
        m_out.box = emptyBox();
        for (const Object& o : m_out.objects) {
            grow(m_out.box, o.box.low);
            grow(m_out.box, o.box.high);
        }
        m_out.tree = RayTree(m_out.triangles);
        return std::move(m_out);
    }

private:
    struct Free {
        void operator()(cgltf_data* d) const { cgltf_free(d); }
    };

    /// A node to be read, and where what it hangs on puts it.
    struct Root {
        cgltf_node* node;
        Matrix      above;
    };

    /// An accessor whose every value lies within the file, on an address it may be read from.
    class Values {
    public:
        Values(const cgltf_data& file, const cgltf_accessor& accessor, cgltf_type type) : m_accessor(accessor)
        {
            if (accessor.is_sparse || !accessor.buffer_view)
                throw SceneError(Reason::Unsupported, "The file keeps its geometry in a way that is not read here (sparse or compressed).");
            const cgltf_buffer_view& view   = *accessor.buffer_view;
            const std::size_t        number = cgltf_component_size(accessor.component_type);
            const std::size_t        value  = cgltf_calc_size(accessor.type, accessor.component_type);
            if (accessor.type != type || number == 0 || accessor.count == 0 || accessor.stride == 0)
                damaged("its numbers are not of the kind they should be.");
            // One subtraction at a time, each of something known to be no larger: no sum can overflow.
            if (view.buffer != file.buffers || view.offset > file.bin_size || view.size > file.bin_size - view.offset
                || accessor.offset > view.size || value > view.size - accessor.offset
                || accessor.count - 1 > (view.size - accessor.offset - value) / accessor.stride)
                damaged("its data is not where it says.");
            const auto start = reinterpret_cast<std::uintptr_t>(file.bin) + view.offset + accessor.offset;
            if (start % number != 0 || accessor.stride % number != 0)
                damaged("its numbers do not lie on their places.");
        }

        [[nodiscard]] std::size_t count() const { return m_accessor.count; }
        [[nodiscard]] std::size_t index(std::size_t i) const { return cgltf_accessor_read_index(&m_accessor, i); }
        [[nodiscard]] Vec3        vector(std::size_t i) const
        {
            std::array<float, k_axes> v{};
            cgltf_accessor_read_float(&m_accessor, i, v.data(), v.size());
            return {v[0], v[1], v[2]};
        }

    private:
        const cgltf_accessor& m_accessor;
    };

    void checkRequirements()
    {
        for (std::size_t i = 0; i < m_file->extensions_required_count; ++i) {
            const std::string_view name = m_file->extensions_required[i];
            if (std::ranges::find(k_readExtensions, name) == k_readExtensions.end() && !name.starts_with(k_materialExtensions))
                throw SceneError(Reason::Unsupported, "The file needs an extension that is not read here: " + std::string(name) + ".");
        }
        if (m_file->buffers_count > 1 || (m_file->buffers_count == 1 && m_file->buffers[0].uri))
            throw SceneError(Reason::Unsupported, "The file keeps its data outside itself. Export it as one GLB.");
        if (m_file->buffers_count == 1) {
            if (!m_file->bin || m_file->buffers[0].size > m_file->bin_size)
                damaged("it ends too early.");
            m_file->buffers[0].data = const_cast<void*>(m_file->bin); // read only; cgltf_free() leaves it alone
        }
    }

    /// Whether there is a mesh at \p node or anywhere below it.
    [[nodiscard]] bool draws(const cgltf_node* node) const { return m_draws[static_cast<std::size_t>(node - m_file->nodes)]; }

    [[nodiscard]] static Matrix placeOf(const cgltf_node* node)
    {
        Matrix m;
        cgltf_node_transform_local(node, m.data());
        return m;
    }

    /// The nodes that are the scene's objects. Every node has at most one parent and a scene's own have none
    /// (cgltf refuses other files), so what hangs on them is a tree, however deep: it is never walked by recursion.
    [[nodiscard]] std::vector<Root> objectRoots()
    {
        m_draws.assign(m_file->nodes_count, false);
        for (std::size_t i = 0; i < m_file->nodes_count; ++i)
            if (m_file->nodes[i].mesh)
                for (const cgltf_node* n = &m_file->nodes[i]; n && !draws(n); n = n->parent)
                    m_draws[static_cast<std::size_t>(n - m_file->nodes)] = true;

        const cgltf_scene* scene = m_file->scene ? m_file->scene : m_file->scenes_count > 0 ? m_file->scenes : nullptr;
        if (!scene)
            return {};
        std::vector<Root> roots;
        const auto        take = [&](cgltf_node* const* nodes, std::size_t count, const Matrix& above) {
            for (std::size_t i = 0; i < count; ++i)
                if (draws(nodes[i]))
                    roots.push_back({nodes[i], above});
        };
        take(scene->nodes, scene->nodes_count, k_identity);
        while (roots.size() == 1 && !roots[0].node->mesh) {
            const Root          only = roots[0];
            const Matrix        here = only.above * placeOf(only.node);
            roots.clear();
            take(only.node->children, only.node->children_count, here);
            if (roots.size() == 1 && roots[0].node->mesh)
                return {only}; // a name of its own round one mesh, not a scene's
        }
        return roots;
    }

    void readObject(const Root& root)
    {
        const std::size_t before = m_out.triangles.size();
        const auto        number = static_cast<std::uint32_t>(m_out.objects.size());
        Box               box    = emptyBox();
        std::vector<Root> left{root};
        while (!left.empty()) {
            const Root   next = left.back();
            const Matrix here = next.above * placeOf(next.node);
            left.pop_back();
            for (std::size_t i = 0; next.node->mesh && i < next.node->mesh->primitives_count; ++i)
                readPart(next.node->mesh->primitives[i], here, number, box);
            for (std::size_t i = next.node->children_count; i-- > 0;)
                if (draws(next.node->children[i]))
                    left.push_back({next.node->children[i], here});
        }
        if (m_out.triangles.size() == before)
            return;
        std::string said;
        if (root.node->name) {
            cgltf_decode_string(root.node->name); // as JSON has it until now
            said = root.node->name;
        }
        const auto  mark    = said.find(k_versionMark);
        std::string name    = trimmed(std::string_view(said).substr(0, mark));
        std::string version = mark == said.npos ? std::string() : trimmed(std::string_view(said).substr(mark + 1));
        if (name.empty())
            name = "object " + std::to_string(number + 1);
        m_out.objects.push_back({std::move(name), std::move(version), box});
    }

    /// Adds the triangles of one piece of a mesh.
    void readPart(const cgltf_primitive& piece, const Matrix& place, std::uint32_t object, Box& box)
    {
        if (++m_parts > m_limits.parts)
            throw SceneError(Reason::TooLarge, "The scene has too many parts.");
        const bool strip = piece.type == cgltf_primitive_type_triangle_strip, fan = piece.type == cgltf_primitive_type_triangle_fan;
        if (!strip && !fan && piece.type != cgltf_primitive_type_triangles)
            return; // points and lines have no surface
        const cgltf_accessor* at = cgltf_find_accessor(&piece, cgltf_attribute_type_position, 0);
        if (!at)
            return;
        const cgltf_accessor*       facing = cgltf_find_accessor(&piece, cgltf_attribute_type_normal, 0);
        const Values                positions(*m_file, *at, cgltf_type_vec3);
        const std::optional<Values> normals = facing ? std::optional<Values>(std::in_place, *m_file, *facing, cgltf_type_vec3) : std::nullopt;
        const std::optional<Values> indices = piece.indices ? std::optional<Values>(std::in_place, *m_file, *piece.indices, cgltf_type_scalar) : std::nullopt;
        if (normals && normals->count() < positions.count())
            damaged("its data is not where it says.");

        const std::size_t corners   = indices ? indices->count() : positions.count();
        const std::size_t triangles = strip || fan ? std::max<std::size_t>(corners, 2) - 2 : corners / 3;
        if (triangles > m_limits.triangles - m_triangles)
            throw SceneError(Reason::TooLarge, "The scene has too many triangles.");
        m_triangles += triangles;

        // Normals keep square to a surface that is stretched when turned by this, not by the place itself.
        const std::array<Vec3, 3> axes{column(place, 0), column(place, 1), column(place, 2)};
        const std::array<Vec3, 3> square{cross(axes[1], axes[2]), cross(axes[2], axes[0]), cross(axes[0], axes[1])};
        const auto                by = [](const std::array<Vec3, 3>& m, Vec3 v) { return m[0] * v.x + m[1] * v.y + m[2] * v.z; };

        const auto part = static_cast<std::uint32_t>(m_parts - 1);
        for (std::size_t t = 0; t < triangles; ++t) {
            // In a strip every other triangle runs the other way round.
            const std::array<std::size_t, 3> which = fan     ? std::array<std::size_t, 3>{0, t + 1, t + 2}
                                                     : strip ? std::array<std::size_t, 3>{t, t + 1 + t % 2, t + 2 - t % 2}
                                                             : std::array<std::size_t, 3>{t * 3, t * 3 + 1, t * 3 + 2};
            Triangle out;
            out.object = object;
            out.part   = part;
            std::array<std::size_t, 3> vertex{};
            for (std::size_t c = 0; c < 3; ++c) {
                vertex[c] = indices ? indices->index(which[c]) : which[c];
                if (vertex[c] >= positions.count())
                    damaged("its data is not where it says.");
                out.corners[c] = zUp(by(axes, positions.vector(vertex[c])) + column(place, 3));
                if (!isFinite(out.corners[c]))
                    damaged("a point in it is nowhere.");
            }
            const Vec3  span = cross(out.corners[1] - out.corners[0], out.corners[2] - out.corners[0]);
            const float size = length(span);
            if (!(size > k_leastSpan) || !std::isfinite(size))
                continue;
            for (std::size_t c = 0; c < 3; ++c) {
                const Vec3 n   = normals ? unit(zUp(by(square, normals->vector(vertex[c])))) : Vec3{};
                out.normals[c] = isFinite(n) && dot(n, n) > 0 ? n : span * (1 / size);
                grow(box, out.corners[c]);
            }
            const Vec3 own = span * (1 / size);
            m_out.flat.push_back(std::ranges::all_of(out.normals, [&](Vec3 n) { return std::fabs(dot(n, own)) > k_flat; }));
            m_out.triangles.push_back(out);
        }
    }

    /// No two objects may be asked for by the same words.
    void nameApart()
    {
        std::map<std::pair<std::string, std::string>, std::size_t> taken; // and how many asked for each
        for (Object& o : m_out.objects) {
            std::string&      told  = o.version.empty() ? o.name : o.version;
            const std::string said  = told;
            std::size_t&      asked = taken[{o.name, o.version}];
            while (++asked > 1) {
                told = said + " (" + std::to_string(asked) + ")";
                if (taken.try_emplace({o.name, o.version}, 1).second)
                    break;
            }
        }
    }

    const Limits&                     m_limits;
    std::vector<std::byte>            m_aligned;
    std::unique_ptr<cgltf_data, Free> m_file;
    std::vector<bool>                 m_draws; //!< For each node, see draws().
    std::size_t                       m_parts = 0, m_triangles = 0; //!< Read so far, against the limits.
    SceneData                         m_out;
};

} // namespace

SceneData readGlb(std::span<const std::byte> glb, const Limits& limits)
{
    return Reader(glb, limits).read();
}

} // namespace glbsketch
