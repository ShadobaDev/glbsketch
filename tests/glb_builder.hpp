/**
 * \file tests/glb_builder.hpp
 * \brief Writes small GLB files in memory, right ones and wrong ones.
 *
 * SPDX-License-Identifier: MIT
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#ifndef GLBSKETCH_TESTS_GLB_BUILDER_HPP
#define GLBSKETCH_TESTS_GLB_BUILDER_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

using Bytes = std::vector<std::byte>;

/// A file put together piece by piece; every list of the JSON may be added to by hand.
class GlbBuilder {
public:
    std::string nodes, meshes, accessors, views, roots, more; //!< The lists' items, a comma after each; more: whole members.
    std::string buffer = "";                                  //!< The one buffer's own members, when not just its size.
    std::string shown  = "\"scene\":0,";                      //!< Which scene the file says to show; may be nothing.
    std::string scenes;                                       //!< Scenes after the one of the roots, a comma before each.

    /// Adds numbers of the type T to the data. \return their accessor.
    template <class T>
    int add(const std::vector<T>& numbers, int componentType, const std::string& type, std::size_t perValue, const std::string& extra = "")
    {
        m_bin.resize((m_bin.size() + 3) / 4 * 4);
        const std::size_t offset = m_bin.size(), size = numbers.size() * sizeof(T);
        m_bin.resize(offset + size);
        std::memcpy(m_bin.data() + offset, numbers.data(), size);
        views += "{\"buffer\":0,\"byteOffset\":" + std::to_string(offset) + ",\"byteLength\":" + std::to_string(size) + "},";
        accessors += "{\"bufferView\":" + std::to_string(m_accessors) + ",\"componentType\":" + std::to_string(componentType) + ",\"count\":"
                   + std::to_string(numbers.size() / perValue) + ",\"type\":\"" + type + "\"" + extra + "},";
        return m_accessors++;
    }
    int points(const std::vector<float>& p) { return add(p, k_float, "VEC3", 3); }
    int indices(const std::vector<std::uint16_t>& i) { return add(i, k_ushort, "SCALAR", 1); }

    /// Adds a mesh of one piece. \return its number.
    int mesh(int positions, const std::string& extra = "")
    {
        meshes += "{\"primitives\":[{\"attributes\":{\"POSITION\":" + std::to_string(positions) + "}" + extra + "}]},";
        return m_meshes++;
    }
    /// Adds a mesh of the box from \p low to \p high, in the scene's axes (z up). \return its number.
    int box(const std::array<float, 3>& low, const std::array<float, 3>& high)
    {
        std::vector<float>         points;
        std::vector<std::uint16_t> corners;
        for (int i = 0; i < 8; ++i) {
            const float x = i & 1 ? high[0] : low[0], y = i & 2 ? high[1] : low[1], z = i & 4 ? high[2] : low[2];
            points.insert(points.end(), {x, z, -y});
        }
        for (const auto& f : std::vector<std::array<std::uint16_t, 4>>{{0, 2, 3, 1}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 6, 7, 3}, {0, 4, 6, 2}, {1, 3, 7, 5}})
            corners.insert(corners.end(), {f[0], f[1], f[2], f[0], f[2], f[3]});
        return mesh(this->points(points), ",\"indices\":" + std::to_string(indices(corners)));
    }
    /// Adds a box as an object.
    void box(const std::string& name, const std::array<float, 3>& low, const std::array<float, 3>& high)
    {
        node("\"name\":\"" + name + "\",\"mesh\":" + std::to_string(box(low, high)));
    }

    /// Adds a node; one that hangs on no other is to be a \p root. \return its number.
    int node(const std::string& members, bool root = true)
    {
        nodes += "{" + members + "},";
        if (root)
            roots += std::to_string(m_nodes) + ",";
        return m_nodes++;
    }

    [[nodiscard]] Bytes write() const
    {
        const auto  list = [](std::string items) { return "[" + (items.empty() ? items : (items.pop_back(), items)) + "]"; };
        std::string json = "{\"asset\":{\"version\":\"2.0\"}," + shown + "\"scenes\":[{\"nodes\":" + list(roots) + "}" + scenes + "],\"nodes\":" + list(nodes)
                         + ",\"meshes\":" + list(meshes) + ",\"accessors\":" + list(accessors) + ",\"bufferViews\":" + list(views) + more
                         + ",\"buffers\":[{" + (buffer.empty() ? "\"byteLength\":" + std::to_string(m_bin.size()) : buffer) + "}]}";
        // Lists with nothing in them are no JSON of a glTF, but cgltf minds only what is wrong.
        json.resize((json.size() + 3) / 4 * 4, ' ');
        Bytes bin = m_bin;
        bin.resize((bin.size() + 3) / 4 * 4);
        Bytes      out;
        const auto u32 = [&](std::size_t v) {
            const auto n = static_cast<std::uint32_t>(v);
            const auto at = out.size();
            out.resize(at + sizeof n);
            std::memcpy(out.data() + at, &n, sizeof n);
        };
        u32(0x46546C67); // glTF
        u32(2);
        u32(12 + 8 + json.size() + 8 + bin.size());
        u32(json.size());
        u32(0x4E4F534A); // JSON
        for (const char c : json)
            out.push_back(static_cast<std::byte>(c));
        u32(bin.size());
        u32(0x004E4942); // BIN
        out.insert(out.end(), bin.begin(), bin.end());
        return out;
    }

    static constexpr int k_byte = 5121, k_ushort = 5123, k_uint = 5125, k_short = 5122, k_float = 5126;

private:
    Bytes m_bin;
    int   m_accessors = 0, m_meshes = 0, m_nodes = 0;
};

#endif // GLBSKETCH_TESTS_GLB_BUILDER_HPP
