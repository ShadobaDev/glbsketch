/**
 * \file src/ray_tree.cpp
 * \brief RayTree: built by the surface area rule, walked near side first.
 *
 * SPDX-License-Identifier: MIT
 *
 * \author ShadobaDev <shadobadev@gmail.com>
 * \date 2026-12-25
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#include "ray_tree.hpp"

#include "vector_math.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>

namespace glbsketch {

namespace {

constexpr std::size_t k_fewLeaves = 4;  //!< Not parted further.
constexpr std::size_t k_bins      = 16; //!< Places tried for a cut along each axis.

/// Past this depth triangles are halved by number, not where they lie best: a scene made for it could otherwise nest
/// them one by one. What is left then halves in at most 32 steps more, so a walk needs no more places than this.
constexpr std::size_t k_deepByPlace = 40;
constexpr std::size_t k_mostWaiting = k_deepByPlace + 34;

/// A ray slips through between two triangles that share an edge unless each reaches this much over it (a share of its side).
constexpr float k_overlap = 1e-5f;
/// A ray meets nothing nearer than this, in metres: not the surface it starts on.
constexpr float k_nearest = 1e-4f;
/// A ray this near to lying in a triangle's plane passes it.
constexpr float k_grazing = 1e-12f;
constexpr float k_noWidth = 1e-6f;
constexpr float k_leastWay = 1e-9f; //!< In place of zero along an axis: it is divided by.

/// Where a box with nothing seen in it is put: no ray gets there.
constexpr float k_nowhere = std::numeric_limits<float>::infinity();

constexpr int k_axes = 3;

[[nodiscard]] float along(Vec3 v, int axis) noexcept
{
    return axis == 0 ? v.x : axis == 1 ? v.y : v.z;
}

[[nodiscard]] float surface(const Box& b) noexcept
{
    const Vec3 d = b.high - b.low;
    return d.x * d.y + d.y * d.z + d.z * d.x;
}

[[nodiscard]] bool meets(const Box& box, Vec3 from, Vec3 inverse, float far) noexcept
{
    float near = 0;
    for (int axis = 0; axis < k_axes; ++axis) {
        const float a = (along(box.low, axis) - along(from, axis)) * along(inverse, axis);
        const float b = (along(box.high, axis) - along(from, axis)) * along(inverse, axis);
        near = std::max(near, std::min(a, b));
        far  = std::min(far, std::max(a, b));
    }
    return far >= near;
}

} // namespace

RayTree::RayTree(std::span<const Triangle> triangles)
{
    m_leaves.reserve(triangles.size());
    for (std::size_t i = 0; i < triangles.size(); ++i) {
        const Triangle& t = triangles[i];
        m_leaves.push_back({t.corners[0], t.corners[1] - t.corners[0], t.corners[2] - t.corners[0], static_cast<std::uint32_t>(i), t.object});
    }
    if (m_leaves.empty())
        return;
    m_nodes.emplace_back();
    split(0, 0, m_leaves.size(), 1);
}

void RayTree::cover(Box& box, const Leaf& leaf) noexcept
{
    grow(box, leaf.corner);
    grow(box, leaf.corner + leaf.toSecond);
    grow(box, leaf.corner + leaf.toThird);
}

void RayTree::split(std::size_t node, std::size_t begin, std::size_t end, std::size_t depth)
{
    const auto centre = [](const Leaf& l) { return l.corner + (l.toSecond + l.toThird) * (1 / 3.f); };
    m_depth = std::max(m_depth, depth);
    Box box = emptyBox(), centres = emptyBox();
    for (std::size_t i = begin; i < end; ++i) {
        cover(box, m_leaves[i]);
        grow(centres, centre(m_leaves[i]));
    }
    m_nodes[node] = {box, static_cast<std::uint32_t>(begin), static_cast<std::uint32_t>(end - begin)};
    if (end - begin <= k_fewLeaves)
        return;

    int         axis = -1;
    std::size_t cut  = 0;
    const auto  binOf = [&](const Leaf& l, int a) {
        const float share = (along(centre(l), a) - along(centres.low, a)) / (along(centres.high, a) - along(centres.low, a));
        return std::min(k_bins - 1, static_cast<std::size_t>(share * static_cast<float>(k_bins)));
    };
    if (depth < k_deepByPlace) {
        struct Bin {
            Box         box   = emptyBox();
            std::size_t count = 0;
        };
        float best = std::numeric_limits<float>::infinity();
        for (int a = 0; a < k_axes; ++a) {
            if (!(along(centres.high, a) - along(centres.low, a) > k_noWidth))
                continue;
            std::array<Bin, k_bins> bins;
            for (std::size_t i = begin; i < end; ++i) {
                Bin& bin = bins[binOf(m_leaves[i], a)];
                cover(bin.box, m_leaves[i]);
                ++bin.count;
            }
            // What a ray pays on the far side of each cut, then on the near side with it.
            std::array<float, k_bins> above{};
            Bin                       gathered;
            const auto                gather = [&](const Bin& bin) {
                if (bin.count == 0)
                    return;
                grow(gathered.box, bin.box.low);
                grow(gathered.box, bin.box.high);
                gathered.count += bin.count;
            };
            const auto cost = [&] { return gathered.count == 0 ? std::numeric_limits<float>::infinity() : static_cast<float>(gathered.count) * surface(gathered.box); };
            for (std::size_t c = k_bins - 1; c > 0; --c) {
                gather(bins[c]);
                above[c] = cost();
            }
            gathered = {};
            for (std::size_t c = 1; c < k_bins; ++c) {
                gather(bins[c - 1]);
                if (const float all = cost() + above[c]; all < best) {
                    best = all;
                    axis = a;
                    cut  = c;
                }
            }
        }
    }
    std::size_t middle = begin + (end - begin) / 2;
    if (axis >= 0) {
        const auto from = m_leaves.begin() + static_cast<std::ptrdiff_t>(begin), to = m_leaves.begin() + static_cast<std::ptrdiff_t>(end);
        const auto parted = static_cast<std::size_t>(std::partition(from, to, [&](const Leaf& l) { return binOf(l, axis) < cut; }) - m_leaves.begin());
        if (parted > begin && parted < end)
            middle = parted;
    }
    const std::size_t two = m_nodes.size();
    m_nodes.resize(two + 2);
    m_nodes[node].first = static_cast<std::uint32_t>(two);
    m_nodes[node].count = 0;
    split(two, begin, middle, depth + 1);
    split(two + 1, middle, end, depth + 1);
}

RayTree::Seen::Seen(const RayTree& tree, Mask mask) : m_leaves(tree.m_leaves), m_nodes(tree.m_nodes), m_mask(std::move(mask))
{
    // From the innermost out: they stand after those they are in.
    for (auto node = m_nodes.rbegin(); node != m_nodes.rend(); ++node) {
        Box  box  = emptyBox();
        bool some = false;
        const auto add = [&](const Box& b) {
            if (b.low.x == k_nowhere)
                return;
            grow(box, b.low);
            grow(box, b.high);
            some = true;
        };
        if (node->count == 0) {
            add(m_nodes[node->first].box);
            add(m_nodes[node->first + 1].box);
        }
        for (std::uint32_t i = node->first; i < node->first + node->count; ++i)
            if (m_mask[m_leaves[i].object]) {
                cover(box, m_leaves[i]);
                some = true;
            }
        node->box = some ? box : Box{{k_nowhere, k_nowhere, k_nowhere}, {k_nowhere, k_nowhere, k_nowhere}};
    }
}

template <bool Any>
bool RayTree::Seen::cast(Vec3 from, Vec3 way, float far, Hit& hit) const noexcept
{
    if (m_nodes.empty())
        return false;
    const auto inverse = [](float w) { return 1 / (std::fabs(w) < k_leastWay ? k_leastWay : w); };
    const Vec3 over{inverse(way.x), inverse(way.y), inverse(way.z)};
    bool       found = false;
    hit.distance     = far;
    std::array<std::uint32_t, k_mostWaiting> waiting;
    std::size_t                              count = 0;
    waiting[count++]                               = 0;
    while (count > 0) {
        const Node& node = m_nodes[waiting[--count]];
        if (!meets(node.box, from, over, hit.distance))
            continue;
        if (node.count == 0) {
            const Box &a = m_nodes[node.first].box, &b = m_nodes[node.first + 1].box;
            const bool secondNearer = dot((a.low + a.high) - (b.low + b.high), way) > 0;
            waiting[count++] = node.first + (secondNearer ? 0 : 1); // the nearer last: it is taken first
            waiting[count++] = node.first + (secondNearer ? 1 : 0);
            continue;
        }
        for (std::uint32_t i = node.first; i < node.first + node.count; ++i) {
            const Leaf& l = m_leaves[i];
            if (!m_mask[l.object])
                continue;
            const Vec3  p     = cross(way, l.toThird);
            const float slant = dot(l.toSecond, p);
            if (std::fabs(slant) < k_grazing)
                continue;
            const float by = 1 / slant;
            const Vec3  s  = from - l.corner;
            const float u  = dot(s, p) * by;
            if (u < -k_overlap || u > 1 + k_overlap)
                continue;
            const Vec3  q = cross(s, l.toSecond);
            const float v = dot(way, q) * by;
            if (v < -k_overlap || u + v > 1 + k_overlap)
                continue;
            const float distance = dot(l.toThird, q) * by;
            if (distance > k_nearest && distance < hit.distance) {
                hit   = {distance, u, v, l.triangle};
                found = true;
                if constexpr (Any)
                    return true;
            }
        }
    }
    return found;
}

bool RayTree::Seen::first(Vec3 from, Vec3 way, float far, Hit& hit) const noexcept
{
    return cast<false>(from, way, far, hit);
}

bool RayTree::Seen::blocked(Vec3 from, Vec3 way, float far) const noexcept
{
    Hit hit;
    return cast<true>(from, way, far, hit);
}

} // namespace glbsketch
