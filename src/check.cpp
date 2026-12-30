/**
 * \file src/check.cpp
 * \brief Tells which things of a scene go through each other, and which hang in the air.
 *
 * SPDX-License-Identifier: MIT
 *
 * \author ShadobaDev <shadobadev@gmail.com>
 * \date 2026-12-30
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#include <glbsketch/check.hpp>

#include "scene_data.hpp"
#include "triangle.hpp"
#include "vector_math.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <numeric>
#include <set>
#include <stdexcept>

namespace glbsketch {

namespace {

constexpr std::size_t k_fewTriangles = 4;     //!< Not parted further.
constexpr float       k_oneCorner    = 1e-5f; //!< Corners no farther apart along any axis are one, in metres.
constexpr float       k_cell         = 1e-4f; //!< Corners are looked for in cells so wide.
constexpr float       k_parallel     = 1e-12f;
constexpr float       k_touch        = 5e-4f; //!< No deeper than this, two things only touch, in metres.
constexpr float       k_firstStep    = 5e-3f; //!< How far a thing is moved at first to see whether it comes free, in metres,
constexpr float       k_laterStep    = 0.1f;  //!< and then by this share of how far it has come.
constexpr float       k_fine         = 5e-4f; //!< How finely that is told, in metres.
constexpr float       k_endless      = std::numeric_limits<float>::infinity();

/// Ways to look for a surface in, along no wall there is likely to be. Two of three decide: one may slip through a seam.
const std::array<Vec3, 3> k_ways{unit({.31f, .17f, .93f}), unit({-.83f, .41f, .37f}), unit({.23f, -.89f, -.39f})};
constexpr int             k_enough = 2;

using Corners = std::array<Vec3, 3>;
using Pair    = std::pair<std::size_t, std::size_t>; //!< Of numbers, the lesser first.

[[nodiscard]] Pair pairOf(std::size_t a, std::size_t b) noexcept
{
    return {std::min(a, b), std::max(a, b)};
}

struct Segment {
    Vec3 from, way; //!< The way all along it.
};

[[nodiscard]] Segment side(const Corners& t, std::size_t i) noexcept
{
    return {t[i], t[(i + 1) % 3] - t[i]};
}

/// The farthest two boxes are apart along an axis. Below zero they overlap, by so much at the least.
[[nodiscard]] float between(const Box& a, const Box& b) noexcept
{
    return std::max({a.low.x - b.high.x, b.low.x - a.high.x, a.low.y - b.high.y, b.low.y - a.high.y, a.low.z - b.high.z, b.low.z - a.high.z});
}

/// How far two boxes are apart, nothing when they meet: no less than this lies between what is in them.
[[nodiscard]] float apart(const Box& a, const Box& b) noexcept
{
    const auto axis = [](float low, float high, float from, float to) { return std::max({0.f, low - to, from - high}); };
    return length({axis(a.low.x, a.high.x, b.low.x, b.high.x), axis(a.low.y, a.high.y, b.low.y, b.high.y), axis(a.low.z, a.high.z, b.low.z, b.high.z)});
}

[[nodiscard]] Box boxOf(const Segment& s) noexcept
{
    Box box = emptyBox();
    grow(box, s.from);
    grow(box, s.from + s.way);
    return box;
}

/// Whether a line crosses \p t, and how many times \p s it does so at.
[[nodiscard]] bool crosses(const Segment& s, const Corners& t, float& at) noexcept
{
    const Vec3  second = t[1] - t[0], third = t[2] - t[0], q = cross(s.way, third), from = s.from - t[0], w = cross(from, second);
    const float slant = dot(second, q);
    if (std::fabs(slant) < k_parallel)
        return false;
    const float u = dot(from, q) / slant, v = dot(s.way, w) / slant;
    at = dot(third, w) / slant;
    return u >= 0 && v >= 0 && u + v <= 1;
}

/// How far \p p is from \p s.
[[nodiscard]] float apart(Vec3 p, const Segment& s) noexcept
{
    const float along = dot(s.way, s.way);
    return length(p - s.from - s.way * (along > 0 ? std::clamp(dot(p - s.from, s.way) / along, 0.f, 1.f) : 0));
}

/// How far \p p is from \p t.
[[nodiscard]] float apart(Vec3 p, const Corners& t) noexcept
{
    const Vec3 up = unit(cross(t[1] - t[0], t[2] - t[0]));
    bool       over = true; // the triangle, and not beside it
    for (std::size_t i = 0; i < 3; ++i)
        over = over && dot(cross(up, side(t, i).way), p - t[i]) >= 0;
    if (over)
        return std::fabs(dot(up, p - t[0]));
    return std::min({apart(p, side(t, 0)), apart(p, side(t, 1)), apart(p, side(t, 2))});
}

[[nodiscard]] float apart(const Segment& a, const Segment& b) noexcept
{
    // Where the lines are nearest, when that is on both; else at an end of one of them.
    const Vec3  from = a.from - b.from;
    const float aa = dot(a.way, a.way), ab = dot(a.way, b.way), bb = dot(b.way, b.way), af = dot(a.way, from), bf = dot(b.way, from);
    const float skew = aa * bb - ab * ab;
    if (skew > k_parallel) {
        const float onA = (ab * bf - bb * af) / skew, onB = (aa * bf - ab * af) / skew;
        if (onA >= 0 && onA <= 1 && onB >= 0 && onB <= 1)
            return length(from + a.way * onA - b.way * onB);
    }
    return std::min({apart(a.from, b), apart(a.from + a.way, b), apart(b.from, a), apart(b.from + b.way, a)});
}

/// How far \p s is from \p t, which it does not go through.
[[nodiscard]] float apart(const Segment& s, const Corners& t) noexcept
{
    float out = std::min(apart(s.from, t), apart(s.from + s.way, t));
    for (std::size_t i = 0; i < 3; ++i)
        out = std::min(out, apart(s, side(t, i)));
    return out;
}

/// A piece of a thing, its triangles in boxes within boxes.
class Piece {
public:
    Piece(std::size_t object, std::vector<Corners> triangles) : m_object(object), m_triangles(std::move(triangles))
    {
        m_nodes.emplace_back();
        split(0, 0, m_triangles.size());
        m_closed = isClosed();
    }

    [[nodiscard]] std::size_t object() const noexcept { return m_object; }
    [[nodiscard]] const Box&  box() const noexcept { return m_nodes[0].box; }
    [[nodiscard]] bool        closed() const noexcept { return m_closed; } //!< Whether it has an inside.
    [[nodiscard]] const std::vector<Corners>& triangles() const noexcept { return m_triangles; }

    /// Calls \p meet for the triangles in every box \p wanted says yes to.
    template <class Wanted, class Meet>
    void visit(const Wanted& wanted, const Meet& meet, std::size_t node = 0) const
    {
        const Node& n = m_nodes[node];
        if (!wanted(n.box))
            return;
        for (std::size_t i = n.first; i < n.first + n.count; ++i)
            meet(m_triangles[i]);
        if (n.count == 0) {
            visit(wanted, meet, n.first);
            visit(wanted, meet, n.first + 1);
        }
    }

    [[nodiscard]] bool has(Vec3 p) const
    {
        int yes = 0;
        for (const Vec3& way : k_ways) {
            const Segment ray{p, way};
            int           crossed = 0;
            visit([&](const Box& b) { return entered(ray, b, k_endless); }, [&](const Corners& t) {
                float at = 0;
                crossed += crosses(ray, t, at) && at > 0 ? 1 : 0;
            });
            yes += crossed % 2;
        }
        return yes >= k_enough;
    }

    /// Places along \p s where it crosses the surface, from 0 to 1.
    [[nodiscard]] std::vector<float> cuts(const Segment& s) const
    {
        std::vector<float> out;
        visit([&](const Box& b) { return entered(s, b, 1); }, [&](const Corners& t) {
            float at = 0;
            if (crosses(s, t, at) && at > 0 && at < 1)
                out.push_back(at);
        });
        return out;
    }

    /// How far \p from is from the surface when that is less than \p most, else \p most. \p from is a point, as a segment with no length, or a segment.
    [[nodiscard]] float distance(const Segment& from, float most) const
    {
        const Box box = boxOf(from);
        visit([&](const Box& b) { return apart(box, b) < most; }, [&](const Corners& t) { most = std::min(most, apart(from, t)); });
        return most;
    }

private:
    /// count 0: two boxes at first and first + 1; else triangles from first on.
    struct Node {
        Box         box;
        std::size_t first = 0, count = 0;
    };

    /// Whether \p s enters \p box before \p far times its length.
    [[nodiscard]] static bool entered(const Segment& s, const Box& box, float far) noexcept
    {
        float      in = 0, out = far;
        const auto axis = [&](float from, float way, float low, float high) {
            if (std::fabs(way) < k_parallel) {
                if (from < low || from > high)
                    out = -1;
                return;
            }
            const float a = (low - from) / way, b = (high - from) / way;
            in  = std::max(in, std::min(a, b));
            out = std::min(out, std::max(a, b));
        };
        axis(s.from.x, s.way.x, box.low.x, box.high.x);
        axis(s.from.y, s.way.y, box.low.y, box.high.y);
        axis(s.from.z, s.way.z, box.low.z, box.high.z);
        return in <= out;
    }

    void split(std::size_t node, std::size_t begin, std::size_t end)
    {
        Box box = emptyBox();
        for (std::size_t i = begin; i < end; ++i)
            for (const Vec3& c : m_triangles[i])
                grow(box, c);
        m_nodes[node] = {box, begin, end - begin};
        if (end - begin <= k_fewTriangles)
            return;
        // Halved by number across the longest side: never deeper than there are halves.
        const Vec3 size   = box.high - box.low;
        const auto centre = [&](const Corners& t) {
            const Vec3 sum = t[0] + t[1] + t[2];
            return size.x >= size.y && size.x >= size.z ? sum.x : size.y >= size.z ? sum.y : sum.z;
        };
        const std::size_t middle = begin + (end - begin) / 2;
        const auto        place  = [&](std::size_t i) { return m_triangles.begin() + static_cast<std::ptrdiff_t>(i); };
        std::nth_element(place(begin), place(middle), place(end), [&](const Corners& a, const Corners& b) { return centre(a) < centre(b); });
        const std::size_t two = m_nodes.size();
        m_nodes.resize(two + 2);
        m_nodes[node].first = two;
        m_nodes[node].count = 0;
        split(two, begin, middle);
        split(two + 1, middle, end);
    }

    /// Whether every side is one of two triangles, or of any even number: the surface has no hole.
    [[nodiscard]] bool isClosed() const
    {
        // A corner is written once for each triangle, and round a seam not quite the same: near ones are given one number.
        std::map<std::array<std::int64_t, 3>, std::vector<std::pair<Vec3, std::size_t>>> cells;
        std::size_t                                                                      count  = 0;
        const auto                                                                       cellOf = [](float v) { return static_cast<std::int64_t>(std::floor(v / k_cell)); };
        const auto numberOf = [&](Vec3 p) {
            for (const float x : {-k_oneCorner, k_oneCorner})
                for (const float y : {-k_oneCorner, k_oneCorner})
                    for (const float z : {-k_oneCorner, k_oneCorner})
                        if (const auto cell = cells.find({cellOf(p.x + x), cellOf(p.y + y), cellOf(p.z + z)}); cell != cells.end())
                            for (const auto& [corner, number] : cell->second)
                                if (between({p, p}, {corner, corner}) <= k_oneCorner)
                                    return number;
            cells[{cellOf(p.x), cellOf(p.y), cellOf(p.z)}].emplace_back(p, count);
            return count++;
        };
        std::map<Pair, std::size_t> sides;
        for (const Corners& t : m_triangles) {
            const std::array<std::size_t, 3> n{numberOf(t[0]), numberOf(t[1]), numberOf(t[2])};
            for (std::size_t i = 0; i < 3; ++i)
                ++sides[pairOf(n[i], n[(i + 1) % 3])];
        }
        return std::ranges::all_of(sides, [](const auto& s) { return s.second % 2 == 0; });
    }

    std::size_t          m_object;
    std::vector<Corners> m_triangles;
    std::vector<Node>    m_nodes;
    bool                 m_closed = false;
};

/// The pieces of the objects asked about.
std::vector<Piece> piecesOf(const SceneData& scene, std::span<const std::size_t> objects)
{
    std::vector<char> asked(scene.objects.size(), 0);
    for (const std::size_t o : objects) {
        if (o >= asked.size())
            throw std::invalid_argument("glbsketch: the scene has no such object");
        asked[o] = 1;
    }
    std::map<std::uint32_t, std::pair<std::size_t, std::vector<Corners>>> parts;
    for (const Triangle& t : scene.triangles)
        if (asked[t.object]) {
            auto& part = parts[t.part];
            part.first = t.object;
            part.second.push_back(t.corners);
        }
    std::vector<Piece> out;
    for (auto& [number, part] : parts)
        out.emplace_back(part.first, std::move(part.second));
    return out;
}

class Checking {
public:
    Checking(const SceneData& scene, std::span<const std::size_t> objects, const CheckOptions& options, std::stop_token stop)
        : m_objects(scene.objects), m_asked(objects.begin(), objects.end()), m_options(options), m_stop(std::move(stop)), m_pieces(piecesOf(scene, objects)), m_joined(m_objects.size())
    {
        std::ranges::sort(m_asked);
        m_asked.erase(std::ranges::unique(m_asked).begin(), m_asked.end());
        std::iota(m_joined.begin(), m_joined.end(), std::size_t{0});
    }

    [[nodiscard]] std::optional<Checked> answer()
    {
        // From left to right, so that each is held only against those it can reach.
        std::ranges::sort(m_pieces, {}, [](const Piece& p) { return p.box().low.x; });
        for (std::size_t i = 0; i < m_pieces.size(); ++i)
            for (std::size_t j = i + 1; j < m_pieces.size() && m_pieces[j].box().low.x <= m_pieces[i].box().high.x + m_options.joined; ++j) {
                const Piece &a = m_pieces[i], &b = m_pieces[j];
                if (m_objects[a.object()].name != m_objects[b.object()].name && between(a.box(), b.box()) <= m_options.joined && !hold(a, b))
                    return std::nullopt;
            }
        Checked out;
        for (const auto& [pair, deepest] : m_through)
            if (const Vec3 move = wayOut(pair, deepest.depth); length(move) > m_options.least)
                out.through.push_back({pair.first, pair.second, move, deepest.at});
        std::ranges::stable_sort(out.through, std::ranges::greater{}, [](const Checked::Through& t) { return length(t.move); });
        for (const auto& pair : m_unsure)
            if (std::ranges::none_of(out.through, [&](const Checked::Through& t) { return t.first == pair.first && t.second == pair.second; }))
                out.unsure.push_back(pair);
        if (!findHanging(out) || m_stop.stop_requested())
            return std::nullopt;
        return out;
    }

private:
    struct Deepest {
        float depth = 0;
        Vec3  at;
    };

    [[nodiscard]] std::size_t root(std::size_t object) const noexcept
    {
        while (m_joined[object] != object)
            object = m_joined[object];
        return object;
    }

    /// Holds two pieces of two things against each other. \return Whether it was not stopped.
    [[nodiscard]] bool hold(const Piece& a, const Piece& b)
    {
        const Pair pair = pairOf(a.object(), b.object());
        bool       cut  = false;
        Deepest    deepest;
        if (const auto known = m_through.find(pair); known != m_through.end())
            deepest = known->second;
        sink(a, {}, b, k_endless, deepest, cut);
        sink(b, {}, a, k_endless, deepest, cut);
        if (m_stop.stop_requested())
            return false;
        if (deepest.depth > k_touch)
            m_through[pair] = deepest;
        if (cut && !a.closed() && !b.closed() && -between(a.box(), b.box()) > m_options.least)
            m_unsure.insert(pair);
        if (root(pair.first) == root(pair.second))
            return true;
        const bool near = cut || gap(a, b, std::nextafter(m_options.joined, k_endless)) <= m_options.joined;
        if (near)
            m_joined[root(pair.first)] = root(pair.second);
        return !m_stop.stop_requested();
    }

    /// How far two pieces whose surfaces do not meet are apart when that is less than \p most, else \p most; when stopped, anything.
    [[nodiscard]] float gap(const Piece& a, const Piece& b, float most) const
    {
        const auto near = [&](const Piece& other) { return [&](const Box& box) { return apart(box, other.box()) < most && !m_stop.stop_requested(); }; };
        a.visit(near(b), [&](const Corners& t) {
            for (std::size_t i = 0; i < 3; ++i)
                most = b.distance(side(t, i), most);
        });
        // The sides of one may all pass the other by, its corner standing on the middle of a face.
        b.visit(near(a), [&](const Corners& t) {
            for (const Vec3& corner : t)
                most = a.distance({corner, {}}, most);
        });
        return most;
    }

    /**
     * \brief Looks for the deepest place of the sides of \p a, moved by \p move, in \p b.
     * \param enough Deeper than this, it is not looked for any longer.
     * \param[in,out] deepest The deepest place so far.
     * \param[out] cut Set when a side crosses the surface of \p b.
     */
    void sink(const Piece& a, Vec3 move, const Piece& b, float enough, Deepest& deepest, bool& cut) const
    {
        const auto near = [&](const Box& unmoved) {
            const Box box{unmoved.low + move, unmoved.high + move};
            if (between(box, b.box()) > 0 || deepest.depth > enough || m_stop.stop_requested())
                return false;
            // With no surface as near as its corners, a box is wholly in or wholly out: most are, and are done with at once.
            const Vec3  centre = (box.low + box.high) * 0.5f;
            const float reach  = length(box.high - centre);
            return b.distance({centre, {}}, reach) < reach || (b.closed() && b.has(centre));
        };
        a.visit(near, [&](const Corners& t) {
            for (std::size_t i = 0; i < 3; ++i) {
                Segment s = side(t, i);
                s.from    = s.from + move;
                if (between(boxOf(s), b.box()) > 0)
                    continue;
                std::vector<float> ends = b.cuts(s);
                cut                     = cut || !ends.empty();
                if (!b.closed())
                    continue;
                ends.insert(ends.end(), {0, 1});
                std::ranges::sort(ends);
                for (std::size_t k = 1; k < ends.size(); ++k) {
                    const Vec3  p     = s.from + s.way * ((ends[k - 1] + ends[k]) / 2);
                    const float depth = depthIn(b, p, deepest.depth);
                    if (depth > deepest.depth)
                        deepest = {depth, p};
                }
            }
        });
    }

    /// Whether the first of \p pair, moved by \p move, is out of the second.
    [[nodiscard]] bool isFree(const Pair& pair, Vec3 move) const
    {
        Deepest deepest{.depth = k_touch, .at = {}};
        bool    cut = false;
        for (const Piece& a : m_pieces) {
            if (a.object() != pair.first)
                continue;
            for (const Piece& b : m_pieces) {
                if (b.object() != pair.second || between({a.box().low + move, a.box().high + move}, b.box()) > 0)
                    continue;
                sink(a, move, b, k_touch, deepest, cut);
                sink(b, move * -1, a, k_touch, deepest, cut);
                if (deepest.depth > k_touch)
                    return false;
            }
        }
        return true;
    }

    /// The shortest move along an axis that takes the first of \p pair out of the second, a place of one being \p depth deep in the
    /// other: no shorter move takes that out. When stopped, anything.
    [[nodiscard]] Vec3 wayOut(const Pair& pair, float depth) const
    {
        constexpr std::array<Vec3, 6> k_axes{{{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}};
        // All six ways a step at a time: the first that is free is the shortest but for a step, and what lies farther is not looked at.
        const auto next = [](float far) { return far + std::max(k_firstStep, far * k_laterStep); };
        for (float blocked = depth - k_touch, far = next(blocked);; blocked = far, far = next(far)) {
            Vec3  best;
            float least = k_endless;
            for (const Vec3& axis : k_axes) {
                if (!isFree(pair, axis * std::min(far, least)))
                    continue;
                float in = blocked, out = std::min(far, least);
                while (out - in > k_fine) {
                    const float between = (in + out) / 2;
                    (isFree(pair, axis * between) ? out : in) = between;
                }
                if (out < least) {
                    least = out;
                    best  = axis * out;
                }
            }
            if (least < k_endless || m_stop.stop_requested())
                return best;
        }
    }

    /// How deep \p p is in \p piece; nothing when it is outside, or no deeper than \p least.
    [[nodiscard]] static float depthIn(const Piece& piece, Vec3 p, float least)
    {
        if (between({p, p}, piece.box()) > -least)
            return 0; // no surface is farther in than the box's side
        if (piece.distance({p, {}}, least) < least)
            return 0; // seen sooner than how deep it is, and most are not the deepest
        const float depth = piece.distance({p, {}}, k_endless);
        return depth > least && piece.has(p) ? depth : 0;
    }

    [[nodiscard]] bool findHanging(Checked& out) const
    {
        float lowest = k_endless;
        for (const std::size_t o : m_asked)
            lowest = std::min(lowest, m_objects[o].box.low.z);
        std::vector<char> stands(m_objects.size(), 0); // by root
        for (const std::size_t o : m_asked)
            if (m_objects[o].box.low.z <= lowest + m_options.joined)
                stands[root(o)] = 1;
        for (const std::size_t o : m_asked) {
            if (stands[root(o)])
                continue;
            // Two pieces are no nearer than their boxes: with the nearest boxes first, most are never looked into.
            struct Two {
                float        least;
                const Piece *mine, *other;
            };
            std::vector<Two> twos;
            for (const Piece& a : m_pieces)
                for (const Piece& b : m_pieces)
                    if (a.object() == o && root(b.object()) != root(o) && m_objects[b.object()].name != m_objects[o].name)
                        twos.push_back({apart(a.box(), b.box()), &a, &b});
            std::ranges::sort(twos, {}, &Two::least);
            Checked::Hanging hanging{o, std::nullopt, k_endless};
            for (const auto& [least, mine, other] : twos) {
                if (least >= hanging.distance)
                    break;
                if (const float far = gap(*mine, *other, hanging.distance); far < hanging.distance)
                    hanging.nearest = other->object(), hanging.distance = far;
                if (m_stop.stop_requested())
                    return false;
            }
            if (!hanging.nearest)
                hanging.distance = 0;
            out.hanging.push_back(hanging);
        }
        return true;
    }

    const std::vector<Object>&                              m_objects;
    std::vector<std::size_t>                                m_asked;
    CheckOptions                                            m_options;
    std::stop_token                                         m_stop;
    std::vector<Piece>                                      m_pieces;
    std::vector<std::size_t>                                m_joined; //!< For each object another it is joined to, or itself.
    std::map<Pair, Deepest>                                 m_through;
    std::set<Pair>                                          m_unsure; //!< Their surfaces meet, and neither has an inside.
};

} // namespace

std::optional<Checked> check(const Scene& scene, std::span<const std::size_t> objects, const CheckOptions& options, std::stop_token stop)
{
    if (!(options.least > 0 && options.joined > 0))
        throw std::invalid_argument("glbsketch: things are checked to more than nothing");
    return Checking(scene.data(), objects, options, std::move(stop)).answer();
}

} // namespace glbsketch
