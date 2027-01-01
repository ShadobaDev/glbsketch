/**
 * \file src/line_finder.cpp
 * \brief LineFinder: a line where neighbours disagree, and one line where two would run together.
 *
 * SPDX-License-Identifier: MIT
 *
 * \author ShadobaDev <shadobadev@gmail.com>
 * \date 2026-12-26
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#include "line_finder.hpp"

#include "rays.hpp"
#include "vector_math.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace glbsketch {

namespace {

constexpr float k_bent = 0.85f; //!< Two surfaces that face so differently (a cosine, or less) have an edge between them.

/// One stands before the other when the step between them is this many times what the picture's own slant explains.
constexpr float k_steps     = 12;
constexpr float k_leastStep = 0.006f; //!< A share of the distance, below which it is no step.
constexpr float k_onePlane  = 0.002f; //!< Metres: two flat faces nearer than this to one plane are one wall, and no line parts them.

/// Two lines nearer to each other than this many times their width, and side by side for that many times the gap, are one.
constexpr int k_apart = 2, k_along = 4;
constexpr int k_mostApart = 8; //!< Pixels, however wide the lines are.
constexpr int k_uneven    = 2; //!< So many rays a sliver may be wider in places: rays fall on slanting lines unevenly.

/// How far \p p is from the surface at \p on, were that flat.
[[nodiscard]] float offPlane(const Point& on, const Point& p) noexcept
{
    return std::fabs(dot(p.at - on.at, on.normal));
}

} // namespace

LineFinder::LineFinder(int columns, int rows, int line, int fineness, float spread)
    : m_columns(columns), m_rows(rows), m_line(line), m_narrow(std::min(k_apart * line, k_mostApart * fineness)), m_step(std::max(k_steps * spread, k_leastStep))
{
}

int LineFinder::reach() const noexcept
{
    constexpr int k_beyond = 3; // the ray after a run, whether that is a stray, and the row below
    return k_along * m_narrow + m_narrow + k_uneven + k_beyond;
}

void LineFinder::start(const std::vector<Point>& points, int top, int bottom)
{
    m_points = &points;
    m_top    = top;
    m_bottom = bottom;
    for (auto* lines : {&m_right, &m_down})
        lines->assign(points.size(), 0);
    for (auto* rays : {&m_met, &m_taken})
        rays->resize(points.size());
}

std::size_t LineFinder::place(int x, int y) const noexcept
{
    return static_cast<std::size_t>(y - m_top) * static_cast<std::size_t>(m_columns) + static_cast<std::size_t>(x);
}

std::size_t LineFinder::stepOf(bool across) const noexcept
{
    return across ? 1 : static_cast<std::size_t>(m_columns);
}

/// The line between two neighbours.
std::uint8_t LineFinder::between(const Point& a, const Point& b) const noexcept
{
    if (!a.met || !b.met)
        return a.met != b.met ? k_outline : 0;
    const float off = std::max(offPlane(a, b), offPlane(b, a)), alike = dot(a.normal, b.normal);
    if (apart(a, b, off))
        return k_outline;
    if (a.part != b.part)
        return a.flat && b.flat && alike > k_oneWay && off < k_onePlane ? 0 : k_outline;
    return alike < k_bent ? k_crease : 0;
}

/// Whether one stands before the other, \p off from its surface.
bool LineFinder::apart(const Point& a, const Point& b, float off) const noexcept
{
    const float step = m_step * std::min(a.distance, b.distance);
    return off > step && length(b.at - a.at) > 2 * step;
}

void LineFinder::compare(int y)
{
    const std::vector<Point>& points = *m_points;
    for (int x = 0; x < m_columns; ++x) {
        const std::size_t at = place(x, y);
        if (x + 1 < m_columns)
            m_right[at] = between(points[at], points[at + 1]);
        if (y + 1 < m_bottom)
            m_down[at] = between(points[at], points[place(x, y + 1)]);
    }
}

void LineFinder::findStrays(int y)
{
    for (int x = 0; x < m_columns; ++x) {
        const std::size_t          at = place(x, y);
        std::optional<std::size_t> to;
        if (x > 0 && x + 1 < m_columns)
            to = strayTo(at, true);
        if (!to && y > m_top && y + 1 < m_bottom)
            to = strayTo(at, false);
        m_met[at] = m_taken[at] = static_cast<std::uint32_t>(to.value_or(at));
    }
}

/// The neighbour whose surface a single ray between two lines lies in, if it is one of the same piece or both are one surface.
std::optional<std::size_t> LineFinder::strayTo(std::size_t at, bool across) const
{
    const auto&       lines = across ? m_right : m_down;
    const std::size_t step  = stepOf(across);
    const Point&      own   = (*m_points)[at];
    if (lines[at - step] == 0 || lines[at] == 0 || !own.met)
        return std::nullopt;
    const bool agree = between((*m_points)[at - step], (*m_points)[at + step]) == 0;
    for (const std::size_t to : {at - step, at + step})
        if (const Point& p = (*m_points)[to]; p.met && (agree || p.part == own.part) && offPlane(p, own) < k_onePlane)
            return to;
    return std::nullopt;
}

void LineFinder::mend(int y)
{
    for (int x = 0; x < m_columns; ++x) {
        const std::size_t at   = place(x, y);
        const auto        line = [&](std::size_t next, std::uint8_t& found) {
            if (m_met[at] != at || m_met[next] != next)
                found = between(met(at), met(next));
        };
        if (x + 1 < m_columns)
            line(at + 1, m_right[at]);
        if (y + 1 < m_bottom)
            line(place(x, y + 1), m_down[at]);
    }
}

void LineFinder::joinSlivers(int y)
{
    for (int x = 0; x < m_columns; ++x) {
        const Run  across = runAt(x, y, true), down = runAt(x, y, false);
        const Run& run = down.count == 0 || (across.count > 0 && across.count <= down.count) ? across : down;
        if (run.count > 0)
            m_taken[place(x, y)] = beyond(run).value_or(m_met[place(x, y)]);
    }
}

/// The run \p x, \p y is in.
LineFinder::Run LineFinder::runAt(int x, int y, bool across) const
{
    const auto&       lines = across ? m_right : m_down;
    const std::size_t step = stepOf(across), at = place(x, y);
    const int         before = across ? x : y - m_top, after = across ? m_columns - 1 - x : m_bottom - 1 - y;
    const Run         none{across, x, y, 0};
    int               back = 0, on = 0;
    while (back < before && lines[at - static_cast<std::size_t>(back + 1) * step] == 0)
        if (++back >= m_narrow + k_uneven)
            return none;
    while (on < after && lines[at + static_cast<std::size_t>(on) * step] == 0)
        if (++on + back >= m_narrow + k_uneven)
            return none;
    if (back == before || on == after)
        return none;
    return {across, across ? x - back : x, across ? y : y - back, back + on + 1};
}

std::pair<std::size_t, std::size_t> LineFinder::endsOf(const Run& run) const noexcept
{
    const std::size_t first = place(run.x, run.y), step = stepOf(run.across);
    return {first - step, first + static_cast<std::size_t>(run.count) * step};
}

void LineFinder::add(Strip& strip, const Run& run) const
{
    ++strip.runs;
    strip.rays += run.count;
    const auto line = [&](Strip::Line& of, const Point& own, const Point& beyond) {
        // A surface seen along itself is far from one ray to the next, yet no step from the next face of the same piece.
        const float off = offPlane(own, beyond), back = offPlane(beyond, own);
        const bool  touches = own.part == beyond.part && std::min(off, back) < k_onePlane;
        const bool  stepped = own.met != beyond.met || (own.met && !touches && apart(own, beyond, std::max(off, back)));
        of.weight += own.met != beyond.met ? k_farAway : between(own, beyond) == k_crease ? 0 : 1 + std::fabs(own.distance - beyond.distance);
        of.steps += stepped ? 1 : 0;
        of.nearer += stepped && beyond.distance < own.distance ? 1 : 0;
    };
    const auto [before, after] = endsOf(run);
    line(strip.before, met(before + stepOf(run.across)), met(before));
    line(strip.after, met(after - stepOf(run.across)), met(after));
}

/// Adds the runs that go on from \p run between the same two things, side by side or corner to corner, to one side
/// (\p way 1) or the other (-1).
void LineFinder::follow(Run run, int way, Strip& strip) const
{
    const auto same = [&](std::size_t a, std::size_t b) { return met(a).met == met(b).met && met(a).part == met(b).part; };
    const int  most = k_along * m_narrow, from = run.y;
    for (int n = 0; n < most; ++n) {
        Run next;
        for (int i = -1; i <= run.count && next.count == 0; ++i) {
            const int x = run.xAt(i) + (run.across ? 0 : way), y = run.yAt(i) + (run.across ? way : 0);
            if (x < 0 || x >= m_columns || y < m_top || y >= m_bottom || std::abs(y - from) > most)
                return;
            const int nearest = std::clamp(i, 0, run.count - 1);
            if (between(met(place(run.xAt(nearest), run.yAt(nearest))), met(place(x, y))) == 0)
                next = runAt(x, y, run.across);
        }
        if (next.count == 0 || !same(endsOf(next).first, endsOf(run).first) || !same(endsOf(next).second, endsOf(run).second))
            return;
        run = next;
        add(strip, run);
    }
}

/// The ray beyond the weaker line of \p run, or nothing when both lines stay.
std::optional<std::uint32_t> LineFinder::beyond(const Run& run) const
{
    const auto [before, after] = endsOf(run);
    if (between(met(before), met(after)) == 0)
        return std::nullopt; // a thin thing before a wide one: without it nothing would be left
    Strip strip;
    add(strip, run);
    follow(run, 1, strip);
    follow(run, -1, strip);
    const bool hairline = strip.rays <= strip.runs * m_line, lengthy = strip.runs >= k_along * m_narrow && strip.rays <= strip.runs * m_narrow;
    if (!hairline && !lengthy)
        return std::nullopt; // the tip of a corner, or wider for the most part
    const bool         onward = strip.after.weight < strip.before.weight;
    const Strip::Line &goes = onward ? strip.after : strip.before, &stays = onward ? strip.before : strip.after;
    if (2 * goes.steps > strip.runs || 2 * stays.nearer > strip.runs)
        return std::nullopt; // an outline, or it is seen past something nearer: that its lines are near is by chance
    return m_met[onward ? after : before];
}

void LineFinder::ink(int y, std::uint8_t* row, const std::vector<std::uint8_t>& numbers, std::uint8_t* whose) const
{
    for (int x = 0; x < m_columns; ++x) {
        const std::size_t  at    = place(x, y);
        const std::uint8_t right = x + 1 < m_columns ? drawn(at, at + 1, m_right[at]) : std::uint8_t{0}, down = y + 1 < m_rows ? drawn(at, place(x, y + 1), m_down[at]) : std::uint8_t{0};
        row[x] = std::max(right, down);
        if (!whose)
            continue;
        const auto owner = [&](std::uint8_t dark, std::size_t next) {
            return dark > 0 && dark == row[x] ? ownerOf((*m_points)[m_taken[at]], (*m_points)[m_taken[next]], numbers) : std::uint8_t{0};
        };
        whose[x] = owner(right, at + 1);
        if (whose[x] == 0)
            whose[x] = owner(down, at + static_cast<std::size_t>(m_columns));
    }
}

std::uint8_t LineFinder::drawn(std::size_t at, std::size_t next, std::uint8_t found) const
{
    // Where a sliver ends, no line parts what was joined from what is left of it.
    const bool here = m_taken[at] != m_met[at], there = m_taken[next] != m_met[next];
    return (found != 0 ? here || there : here && there) ? between((*m_points)[m_taken[at]], (*m_points)[m_taken[next]]) : found;
}

void LineFinder::takenAway(int y, std::uint8_t* strays, std::uint8_t* slivers) const
{
    for (int x = 0; x < m_columns; ++x) {
        const std::size_t at = place(x, y);
        strays[x] = slivers[x] = 0;
        const auto line = [&](std::size_t next, std::uint8_t mended) {
            if (drawn(at, next, mended) != 0)
                return;
            slivers[x] = std::max(slivers[x], mended);
            strays[x]  = std::max(strays[x], mended != 0 ? std::uint8_t{0} : between((*m_points)[at], (*m_points)[next]));
        };
        if (x + 1 < m_columns)
            line(at + 1, m_right[at]);
        if (y + 1 < m_rows)
            line(place(x, y + 1), m_down[at]);
    }
}

Gap LineFinder::gap(const Point& a, const Point& b) const noexcept
{
    // As apart() has it: a step is as long as it is far from the surface, and at most half the way from one place to the other.
    return {.turn       = std::acos(std::clamp(dot(a.normal, b.normal), -1.f, 1.f)) / k_degree,
            .turnOfLine = std::acos(k_bent) / k_degree,
            .step       = std::min(std::max(offPlane(a, b), offPlane(b, a)), length(b.at - a.at) / 2),
            .stepOfLine = m_step * std::min(a.distance, b.distance)};
}

/// Whose the line between two rays is, as \p numbers has it for each part.
std::uint8_t LineFinder::ownerOf(const Point& a, const Point& b, const std::vector<std::uint8_t>& numbers) const noexcept
{
    const auto of = [&](const Point& p) { return p.met ? numbers[p.part] : std::uint8_t{0}; };
    const std::uint8_t first = of(a), second = of(b), nearer = a.distance < b.distance ? first : second;
    const bool         touch = a.met && b.met && !apart(a, b, std::max(offPlane(a, b), offPlane(b, a)));
    return touch && nearer == 0 ? std::max(first, second) : nearer;
}

} // namespace glbsketch
