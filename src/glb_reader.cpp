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

#include "json_values.hpp"
#include "vector_math.hpp"

#include "cgltf.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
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

/// \p n as it is read: 10,874,568.
[[nodiscard]] std::string grouped(std::size_t n)
{
    constexpr std::size_t k_group = 3;
    std::string           out     = std::to_string(n);
    for (std::size_t at = out.size(); at > k_group;)
        out.insert(at -= k_group, ",");
    return out;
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

/// Memory for cgltf, up to so much at a time. It is not told how large what it gives back was, so each piece says it.
class Budget {
public:
    explicit Budget(std::size_t bytes) : m_left(bytes) {}

    [[nodiscard]] cgltf_memory_options forCgltf() { return {take, giveBack, this}; }

private:
    static constexpr std::size_t k_heading = alignof(std::max_align_t);

    static void* take(void* self, cgltf_size size)
    {
        auto& left = static_cast<Budget*>(self)->m_left;
        if (left < k_heading || size > left - k_heading)
            return nullptr;
        auto* const at = static_cast<std::byte*>(std::malloc(size + k_heading));
        if (!at)
            return nullptr; // GCOVR_EXCL_LINE: a test cannot use up the computer's memory
        std::memcpy(at, &size, sizeof size);
        left -= size + k_heading;
        return at + k_heading;
    }
    static void giveBack(void* self, void* given)
    {
        if (!given)
            return;
        auto* const at   = static_cast<std::byte*>(given) - k_heading;
        std::size_t size = 0;
        std::memcpy(&size, at, sizeof size);
        static_cast<Budget*>(self)->m_left += size + k_heading;
        std::free(at);
    }

    std::size_t m_left;
};

class Reader {
public:
    Reader(std::span<const std::byte> glb, const Limits& limits) : m_limits(limits), m_budget(limits.memory)
    {
        if (glb.size() > limits.bytes)
            tooLarge(glb.size(), limits.bytes);
        // cgltf reads numbers where they lie: the file's own alignment only holds from an aligned start.
        if (reinterpret_cast<std::uintptr_t>(glb.data()) % k_widestNumber != 0) {
            m_aligned.assign(glb.begin(), glb.end());
            glb = m_aligned;
        }
        cgltf_options options{};
        options.type           = cgltf_file_type_glb;
        options.memory         = m_budget.forCgltf();
        cgltf_data*        raw = nullptr;
        const cgltf_result rc  = cgltf_parse(&options, glb.data(), glb.size(), &raw);
        m_file.reset(raw);
        switch (rc) {
        case cgltf_result_success: break;
        case cgltf_result_unknown_format:
        case cgltf_result_legacy_gltf: throw SceneError(Reason::NotGlb, "This is not a GLB 2.0 file.");
        case cgltf_result_out_of_memory: throw SceneError(Reason::TooLarge, "The file describes more than can be read.");
        case cgltf_result_data_too_short: damaged("it ends too early.");
        default: damaged("its description cannot be read.");
        }
        checkRequirements();
    }

    SceneData read()
    {
        const std::vector<Root> roots = objectRoots();
        count(roots);
        for (const Root& root : roots)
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

    /// Whether a piece of a mesh is a surface. Points and lines are none.
    [[nodiscard]] static bool isSurface(const cgltf_primitive& piece)
    {
        return (piece.type == cgltf_primitive_type_triangles || piece.type == cgltf_primitive_type_triangle_strip || piece.type == cgltf_primitive_type_triangle_fan)
               && cgltf_find_accessor(&piece, cgltf_attribute_type_position, 0);
    }

    /// Whether \p node has a surface of its own.
    [[nodiscard]] bool isSolid(const cgltf_node* node) const { return node->mesh && m_solid[static_cast<std::size_t>(node->mesh - m_file->meshes)]; }

    /// Whether there is a surface at \p node or anywhere below it.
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
        for (std::size_t i = 0; i < m_file->meshes_count; ++i) // once each: a mesh may be used by every node
            m_solid.push_back(std::any_of(m_file->meshes[i].primitives, m_file->meshes[i].primitives + m_file->meshes[i].primitives_count, isSurface));
        m_draws.assign(m_file->nodes_count, false);
        for (std::size_t i = 0; i < m_file->nodes_count; ++i)
            if (isSolid(&m_file->nodes[i]))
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
        std::vector<bool> listed(m_file->nodes_count);
        for (std::size_t i = 0; i < scene->nodes_count; ++i) {
            const auto node = static_cast<std::size_t>(scene->nodes[i] - m_file->nodes);
            if (listed[node])
                damaged("a thing is in it twice.");
            listed[node] = true;
        }
        take(scene->nodes, scene->nodes_count, k_identity);
        while (roots.size() == 1 && !isSolid(roots[0].node)) {
            const Root          only = roots[0];
            const Matrix        here = only.above * placeOf(only.node);
            roots.clear();
            take(only.node->children, only.node->children_count, here);
            if (roots.size() == 1 && isSolid(roots[0].node))
                return {only}; // a name of its own round one mesh, not a scene's
        }
        return roots;
    }

    /// Calls \p read for each piece of a mesh at \p root and below it, with its place.
    template <class Read>
    void eachPart(const Root& root, const Read& read) const
    {
        std::vector<Root> left{root};
        while (!left.empty()) {
            const Root   next = left.back();
            const Matrix here = next.above * placeOf(next.node);
            left.pop_back();
            for (std::size_t i = 0; next.node->mesh && i < next.node->mesh->primitives_count; ++i)
                read(next.node->mesh->primitives[i], here);
            for (std::size_t i = next.node->children_count; i-- > 0;)
                if (draws(next.node->children[i]))
                    left.push_back({next.node->children[i], here});
        }
    }

    /// Of a surface with so many corners.
    [[nodiscard]] static std::size_t trianglesOf(const cgltf_primitive& piece, std::size_t corners)
    {
        return piece.type == cgltf_primitive_type_triangles ? corners / 3 : std::max<std::size_t>(corners, 2) - 2;
    }

    /// Holds what is to be read against the limits, and takes memory for it: to the end, so that it can be told how much there is.
    void count(const std::vector<Root>& roots)
    {
        std::size_t parts = 0, triangles = 0;
        for (const Root& root : roots)
            eachPart(root, [&](const cgltf_primitive& piece, const Matrix&) {
                if (++parts > m_limits.parts)
                    throw SceneError(Reason::TooLarge, "The scene has more than " + grouped(m_limits.parts) + " parts, the limit.");
                if (isSurface(piece))
                    triangles += trianglesOf(piece, piece.indices ? Values(*m_file, *piece.indices, cgltf_type_scalar).count()
                                                                  : Values(*m_file, *cgltf_find_accessor(&piece, cgltf_attribute_type_position, 0), cgltf_type_vec3).count());
            });
        if (triangles > m_limits.triangles)
            throw SceneError(Reason::TooLarge, "The scene has " + grouped(triangles) + " triangles; the limit is " + grouped(m_limits.triangles) + ".");
        m_out.triangles.reserve(triangles);
        m_out.flat.reserve(triangles);
    }

    void readObject(const Root& root)
    {
        const std::size_t before = m_out.triangles.size();
        const auto        number = static_cast<std::uint32_t>(m_out.objects.size());
        Box               box    = emptyBox();
        eachPart(root, [&](const cgltf_primitive& piece, const Matrix& here) { readPart(piece, here, number, box); });
        if (m_out.triangles.size() == before)
            return;
        const std::string said = root.node->name ? jsonText(root.node->name) : std::string();
        const auto  mark    = said.find(k_versionMark);
        std::string name    = trimmed(std::string_view(said).substr(0, mark));
        std::string version = mark == said.npos ? std::string() : trimmed(std::string_view(said).substr(mark + 1));
        if (name.empty())
            name = "object " + std::to_string(number + 1);
        m_out.objects.push_back({std::move(name), std::move(version), box, static_cast<std::size_t>(root.node - m_file->nodes), extrasOf(root.node->extras)});
    }

    /// As the file has it: of a string, cgltf leaves the quotes out.
    [[nodiscard]] std::string extrasOf(const cgltf_extras& extras) const
    {
        const std::string said = extras.data ? extras.data : "";
        return extras.data && m_file->json[extras.start_offset - 1] == '"' ? '"' + said + '"' : said;
    }

    /// Adds the triangles of one piece of a mesh.
    void readPart(const cgltf_primitive& piece, const Matrix& place, std::uint32_t object, Box& box)
    {
        const auto part = static_cast<std::uint32_t>(m_out.parts.size());
        m_out.parts.push_back(k_noObject);
        if (!isSurface(piece))
            return;
        const bool            strip = piece.type == cgltf_primitive_type_triangle_strip, fan = piece.type == cgltf_primitive_type_triangle_fan;
        const cgltf_accessor* at    = cgltf_find_accessor(&piece, cgltf_attribute_type_position, 0);
        const cgltf_accessor*       facing = cgltf_find_accessor(&piece, cgltf_attribute_type_normal, 0);
        const Values                positions(*m_file, *at, cgltf_type_vec3);
        const std::optional<Values> normals = facing ? std::optional<Values>(std::in_place, *m_file, *facing, cgltf_type_vec3) : std::nullopt;
        const std::optional<Values> indices = piece.indices ? std::optional<Values>(std::in_place, *m_file, *piece.indices, cgltf_type_scalar) : std::nullopt;
        if (normals && normals->count() < positions.count())
            damaged("its data is not where it says.");

        if (piece.indices && piece.indices->component_type != cgltf_component_type_r_8u && piece.indices->component_type != cgltf_component_type_r_16u
            && piece.indices->component_type != cgltf_component_type_r_32u)
            damaged("its corners are not counted in whole numbers.");

        const std::size_t corners   = indices ? indices->count() : positions.count();
        const std::size_t triangles = trianglesOf(piece, corners);

        // Normals keep square to a surface that is stretched when turned by this, not by the place itself.
        const std::array<Vec3, 3> axes{column(place, 0), column(place, 1), column(place, 2)};
        const std::array<Vec3, 3> square{cross(axes[1], axes[2]), cross(axes[2], axes[0]), cross(axes[0], axes[1])};
        const float               way = dot(axes[0], square[0]) < 0 ? -1.f : 1.f; // mirrored, all of it would face inwards
        const auto                by = [](const std::array<Vec3, 3>& m, Vec3 v) { return m[0] * v.x + m[1] * v.y + m[2] * v.z; };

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
            const Vec3  span = cross(out.corners[1] - out.corners[0], out.corners[2] - out.corners[0]) * way;
            const float size = length(span);
            if (!(size > k_leastSpan) || !std::isfinite(size))
                continue;
            for (std::size_t c = 0; c < 3; ++c) {
                const Vec3 n   = normals ? unit(zUp(by(square, normals->vector(vertex[c])))) * way : Vec3{};
                out.normals[c] = isFinite(n) && dot(n, n) > 0 ? n : span * (1 / size);
                grow(box, out.corners[c]);
            }
            const Vec3 own = span * (1 / size);
            m_out.flat.push_back(std::ranges::all_of(out.normals, [&](Vec3 n) { return std::fabs(dot(n, own)) > k_flat; }));
            m_out.triangles.push_back(out);
            m_out.parts[part] = object;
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
    Budget                            m_budget; //!< Outlives what is taken from it.
    std::unique_ptr<cgltf_data, Free> m_file;
    std::vector<bool>                 m_solid; //!< For each mesh, whether it has triangles.
    std::vector<bool>                 m_draws; //!< For each node, see draws().
    SceneData                         m_out;
};

} // namespace

void tooLarge(std::size_t bytes, std::size_t most)
{
    constexpr std::size_t k_megabyte = std::size_t{1} << 20; // the one up of the file and the one down of the limit: never the same
    throw SceneError(Reason::TooLarge, "The file is " + grouped(bytes / k_megabyte + 1) + " MB; the limit is " + grouped(most / k_megabyte) + " MB.");
}

SceneData readGlb(std::span<const std::byte> glb, const Limits& limits)
{
    return Reader(glb, limits).read();
}

} // namespace glbsketch
