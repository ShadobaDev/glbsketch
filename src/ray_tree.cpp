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
#include <future>
#include <limits>
#include <thread>
#include <utility>

namespace glbsketch {

namespace {

constexpr std::size_t k_fewLeaves = 4;  //!< Not parted further.
constexpr std::size_t k_bins      = 16; //!< Places tried for a cut along each axis.
constexpr std::size_t k_forOne    = 1 << 13; //!< Leaves one thread parts sooner than a second one begins.

/// Past this depth triangles are halved by number, not where they lie best: a scene made for it could otherwise nest
/// them one by one. What is left then halves in at most 32 steps more, so a walk needs no more places than this.
constexpr std::size_t k_deepByPlace = 40;
constexpr std::size_t k_mostWaiting = k_deepByPlace + 34;

/// A ray slips through between two triangles that share an edge unless each reaches this much over it (a share of its side).
constexpr float k_overlap = 1e-5f;
/// Surfaces apart by less than this share of the way are in one place: the first of them in the scene is seen, everywhere.
constexpr float k_onePlace = 1e-5f;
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

// Of values, not of references as in the standard library: some compilers go through memory for those, and this is where
// drawing spends its time.
[[nodiscard]] constexpr float larger(float a, float b) noexcept
{
    return a > b ? a : b;
}
[[nodiscard]] constexpr float smaller(float a, float b) noexcept
{
    return a < b ? a : b;
}

/// A ray as boxes are tried against it.
struct Way {
    Vec3 from, over;                //!< over: one by its way.
    bool backX, backY, backZ;       //!< Along which axes it goes down.

    Way(Vec3 start, Vec3 way) noexcept : from(start), over{inverse(way.x), inverse(way.y), inverse(way.z)}, backX(over.x < 0), backY(over.y < 0), backZ(over.z < 0) {}

    [[nodiscard]] static float inverse(float w) noexcept { return 1 / (std::fabs(w) < k_leastWay ? k_leastWay : w); }

    /// How far off it enters \p box, or k_nowhere when it does not before \p far.
    [[nodiscard]] float enters(const Box& box, float far) const noexcept
    {
        const float x = ((backX ? box.high.x : box.low.x) - from.x) * over.x, pastX = ((backX ? box.low.x : box.high.x) - from.x) * over.x;
        const float y = ((backY ? box.high.y : box.low.y) - from.y) * over.y, pastY = ((backY ? box.low.y : box.high.y) - from.y) * over.y;
        const float z = ((backZ ? box.high.z : box.low.z) - from.z) * over.z, pastZ = ((backZ ? box.low.z : box.high.z) - from.z) * over.z;
        const float near = larger(larger(x, y), larger(z, 0)), past = smaller(smaller(pastX, pastY), smaller(pastZ, far));
        return near <= past ? near : k_nowhere;
    }
};

} // namespace

unsigned spareThreads() noexcept
{
    constexpr unsigned k_leftFree = 2;
    const unsigned     there      = std::thread::hardware_concurrency();
    return there > k_leftFree ? there - k_leftFree : 1;
}

RayTree::RayTree(std::span<const Triangle> triangles, unsigned threads)
{
    m_leaves.reserve(triangles.size());
    for (std::size_t i = 0; i < triangles.size(); ++i) {
        const Triangle& t = triangles[i];
        m_leaves.push_back({t.corners[0], t.corners[1] - t.corners[0], t.corners[2] - t.corners[0], static_cast<std::uint32_t>(i), t.object});
    }
    m_nodes.emplace_back();
    m_depth = split(m_nodes, 0, 0, m_leaves.size(), 1, threads > 0 ? threads : spareThreads());
    m_nodes.shrink_to_fit();
}

void RayTree::cover(Box& box, const Leaf& leaf) noexcept
{
    grow(box, leaf.corner);
    grow(box, leaf.corner + leaf.toSecond);
    grow(box, leaf.corner + leaf.toThird);
}

std::size_t RayTree::split(std::vector<Node>& nodes, std::size_t node, std::size_t begin, std::size_t end, std::size_t depth, unsigned threads)
{
    const auto centre = [](const Leaf& l) { return l.corner + (l.toSecond + l.toThird) * (1 / 3.f); };
    Box box = emptyBox(), centres = emptyBox();
    for (std::size_t i = begin; i < end; ++i) {
        cover(box, m_leaves[i]);
        grow(centres, centre(m_leaves[i]));
    }
    nodes[node] = {box, static_cast<std::uint32_t>(begin), static_cast<std::uint32_t>(end - begin)};
    if (end - begin <= k_fewLeaves)
        return depth;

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
    const std::size_t two = nodes.size();
    nodes.resize(two + 2);
    nodes[node].first = static_cast<std::uint32_t>(two);
    nodes[node].count = 0;
    if (threads < 2 || end - begin <= k_forOne) {
        const std::size_t deep = split(nodes, two, begin, middle, depth + 1, 1);
        return std::max(deep, split(nodes, two + 1, middle, end, depth + 1, 1));
    }
    // Each side by itself, with threads for its share of the leaves, then one after the other as a single thread would have put them.
    const auto               share = static_cast<unsigned>(std::size_t{threads} * (middle - begin) / (end - begin));
    const unsigned           lower = std::clamp(share, 1u, threads - 1);
    std::array<std::vector<Node>, 2> sides;
    const auto               side  = [&](std::size_t which, std::size_t from, std::size_t to, unsigned own) {
        sides[which].resize(1);
        return split(sides[which], 0, from, to, depth + 1, own);
    };
    auto              other = std::async([&] { return side(0, begin, middle, lower); });
    const std::size_t deep  = side(1, middle, end, threads - lower);
    const std::size_t most  = std::max(deep, other.get());
    for (std::size_t which = 0; which < sides.size(); ++which) {
        const auto moved = static_cast<std::uint32_t>(nodes.size() - 1); // all but the side's own box, which has its place already
        for (Node& n : sides[which])
            if (n.count == 0)
                n.first += moved;
        nodes[two + which] = sides[which][0];
        nodes.insert(nodes.end(), sides[which].begin() + 1, sides[which].end());
        sides[which] = {};
    }
    return most;
}

void RayTree::passing(Vec3 from, Vec3 way, std::vector<std::uint32_t>& out) const
{
    const Way                  ray(from, way);
    std::vector<std::uint32_t> waiting{0};
    while (!waiting.empty()) {
        const Node& node = m_nodes[waiting.back()];
        waiting.pop_back();
        if (ray.enters(node.box, k_farAway) == k_nowhere)
            continue;
        for (std::uint32_t i = node.first; i < node.first + node.count; ++i)
            out.push_back(m_leaves[i].triangle);
        if (node.count == 0)
            waiting.insert(waiting.end(), {node.first, node.first + 1});
    }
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

/// Whether the ray meets \p leaf nearer than \p far, and where.
bool RayTree::Seen::meets(const Leaf& leaf, Vec3 from, Vec3 way, float far, Hit& hit) noexcept
{
    const Vec3  p     = cross(way, leaf.toThird);
    const float slant = dot(leaf.toSecond, p);
    if (std::fabs(slant) < k_grazing)
        return false;
    const float by = 1 / slant;
    const Vec3  s  = from - leaf.corner;
    const float u  = dot(s, p) * by;
    if (u < -k_overlap || u > 1 + k_overlap)
        return false;
    const Vec3  q = cross(s, leaf.toSecond);
    const float v = dot(way, q) * by;
    if (v < -k_overlap || u + v > 1 + k_overlap)
        return false;
    const float distance = dot(leaf.toThird, q) * by;
    if (!(distance > k_nearest && distance < far))
        return false;
    hit = {distance, u, v, leaf.triangle};
    return true;
}

/// Calls \p meet for each leaf seen in a box the ray enters nearer than \p far, the nearer box first. It may lower \p far: to
/// where it met something, or below zero to end the walk.
template <class Meet>
void RayTree::Seen::walk(Vec3 from, Vec3 way, float& far, const Meet& meet) const noexcept
{
    struct Waiting {
        std::uint32_t node;
        float         near;
    };
    const Way                          ray(from, way);
    std::array<Waiting, k_mostWaiting> waiting;
    std::size_t                        count = 0;
    waiting[count++]                         = {0, ray.enters(m_nodes[0].box, far)};
    while (count > 0) {
        const Waiting next = waiting[--count];
        if (next.near > far)
            continue;
        const Node& node = m_nodes[next.node];
        for (std::uint32_t i = node.first; i < node.first + node.count; ++i)
            if (m_mask[m_leaves[i].object])
                meet(i);
        if (node.count > 0)
            continue;
        Waiting a{node.first, ray.enters(m_nodes[node.first].box, far)}, b{node.first + 1, ray.enters(m_nodes[node.first + 1].box, far)};
        if (a.near < b.near)
            std::swap(a, b);
        if (a.near < k_nowhere)
            waiting[count++] = a;
        if (b.near < k_nowhere)
            waiting[count++] = b; // the nearer last: it is taken first
    }
}

bool RayTree::Seen::first(Vec3 from, Vec3 way, float far, Hit& hit) const noexcept
{
    bool found = false;
    walk(from, way, far, [&](std::uint32_t i) {
        Hit now;
        if (!meets(m_leaves[i], from, way, far, now))
            return;
        const float beside = hit.distance * k_onePlace;
        if (!found || now.distance < hit.distance - beside || (now.distance < hit.distance + beside && now.triangle < hit.triangle)) {
            hit   = now;
            far   = now.distance * (1 + k_onePlace);
            found = true;
        }
    });
    return found;
}

bool RayTree::Seen::blocked(Vec3 from, Vec3 way, float far, std::uint32_t except) const noexcept
{
    bool found = false;
    walk(from, way, far, [&](std::uint32_t i) {
        Hit hit;
        if (m_leaves[i].object != except && meets(m_leaves[i], from, way, far, hit)) {
            found = true;
            far   = -1;
        }
    });
    return found;
}

} // namespace glbsketch
