/**
 * \file src/drawing.cpp
 * \brief Draws a shot: a ray for each point, what light reaches it, and the lines between them.
 *
 * SPDX-License-Identifier: MIT
 *
 * \author ShadobaDev <shadobadev@gmail.com>
 * \date 2026-12-25
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#include <glbsketch/drawing.hpp>

#include "inside.hpp"
#include "line_finder.hpp"
#include "rays.hpp"
#include "scene_data.hpp"
#include "shot_objects.hpp"
#include "vector_math.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <limits>
#include <memory>
#include <stdexcept>
#include <thread>

namespace glbsketch {

namespace {

constexpr int k_finest = 8;

constexpr std::size_t k_mostSubjects = 255; //!< A byte tells them apart, and 0 is none.

/// A picture is drawn in bands of so many rays, each held whole while it is drawn (some 190 MB): a tall picture would
/// take gigabytes at once.
constexpr std::size_t k_bandRays = 4'000'000;

constexpr float k_thickest = 24; //!< A line, in pixels.

constexpr float k_offSurface = 0.003f; //!< Metres: a shadow is looked for from this much above a surface.
constexpr float k_upright    = 0.9f;   //!< A surface that faces this much up or down has no level side to measure from.
constexpr float k_facing     = 0.05f;  //!< Light this slanting (a cosine) reaches nothing.

/// Occlusion is looked for around a place in so many ways, and each ray looks a few of them. A block of rays so wide and tall looks
/// all, and each ray is given what the block round it found: one alone would leave streaks on a bare wall. LineFinder::reach() is longer than
/// half a block, so a band has the rays for it.
constexpr int   k_block = 8, k_waysOfRay = 8, k_ways = k_block * k_block * k_waysOfRay;
constexpr float k_shutIn = 1; //!< Metres: what is farther off shuts nothing in.
/// Rays of a block that met surfaces turned from one another more than this (a cosine), or farther apart than this (metres), do not share.
constexpr float k_shareTurn = 0.9f, k_shareStep = 0.02f;

constexpr std::uint8_t k_dark = 255; //!< In full shadow.

constexpr float k_gridShift = 1e-3f;  //!< So that a floor at exactly a line's height does not flicker between two.
constexpr float k_gridAxis  = 0.5f;   //!< A surface has the lines of the axes it does not face.

/// A thing that shines.
struct Source {
    Vec3          at;
    std::uint32_t object = 0;
};

[[nodiscard]] std::vector<Source> sourcesOf(const SceneData& scene, const Shot& shot)
{
    const auto          shown = versionsOf(scene, shot);
    std::vector<Source> out;
    for (const std::string& name : shot.light.sources)
        if (const auto it = shown.find(name); it != shown.end()) {
            const Box& b = scene.objects[it->second].box;
            out.push_back({(b.low + b.high) * 0.5f, static_cast<std::uint32_t>(it->second)});
        }
    return out;
}

/// How dark a place is that \p missed of \p all lights do not reach. The first ones count less: what a lamp lights in a room
/// is not half dark for want of the sun.
[[nodiscard]] std::uint8_t darkness(std::size_t missed, std::size_t all)
{
    const float share = static_cast<float>(missed) / static_cast<float>(all);
    return static_cast<std::uint8_t>(std::lround(share * share * k_dark));
}

/// How far \p at, on \p t, is under the round surface the triangle stands for: up to the planes its corners' normals say, each as
/// much as the place is that corner's. \p side: 1, or -1 where the triangle is seen from behind.
[[nodiscard]] Vec3 upToRound(const Triangle& t, const Hit& hit, Vec3 at, float side)
{
    const std::array<float, 3> shares{1 - hit.u - hit.v, hit.u, hit.v};
    Vec3                       up;
    for (std::size_t i = 0; i < shares.size(); ++i)
        up = up + t.normals[i] * (shares[i] * side * std::max(0.f, side * dot(t.corners[i] - at, t.normals[i])));
    return up;
}

/// Ways out of a surface that faces along z, thicker where they leave it straight, as light from all round counts there.
[[nodiscard]] std::array<Vec3, k_ways> waysOut()
{
    constexpr float         k_golden = 2.3999632f; // radians: each is turned so much from the last, and none lies over another
    std::array<Vec3, k_ways> out;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float share = (static_cast<float>(i) + 0.5f) / static_cast<float>(k_ways), turn = k_golden * static_cast<float>(i);
        out[i] = {std::sqrt(share) * std::cos(turn), std::sqrt(share) * std::sin(turn), std::sqrt(1 - share)};
    }
    return out;
}

/// Threads that share out rows among themselves, one at a time: some rows take much longer than others.
class Crew {
public:
    Crew(unsigned size, const std::stop_token& stop) : m_size(size), m_stop(stop) {}

    /// Calls \p row, which throws nothing, for each from \p first on, before \p last. \return Whether it was not stopped.
    template <class Row>
    bool each(int first, int last, const Row& row) const
    {
        std::atomic<int> next = first;
        const auto       work = [&] {
            for (int y; !m_stop.stop_requested() && (y = next++) < last;)
                row(y);
        };
        {
            std::vector<std::jthread> others;
            for (unsigned i = 1; i < std::min(m_size, static_cast<unsigned>(last - first)); ++i)
                others.emplace_back(work);
            work();
        }
        return !m_stop.stop_requested();
    }

private:
    unsigned               m_size;
    const std::stop_token& m_stop;
};

/// Draws one picture, a band at a time.
class Painter {
public:
    /// \param inside To be filled, if there is one.
    Painter(const SceneData& scene, const Shot& shot, const DrawOptions& options, Inside* inside = nullptr)
        : m_inside(inside), m_scene(scene), m_options(options), m_light(shot.light), m_from(shot.camera.at),
          m_rays(shot.camera, static_cast<float>(options.width) / static_cast<float>(options.height)), m_kept(seenOf(scene, drawnMask(scene, shot))), m_seen(*m_kept),
          m_sources(sourcesOf(scene, shot)), m_columns(options.width * options.fineness), m_rows(options.height * options.fineness),
          m_line(std::max(1, static_cast<int>(std::lround(options.line * static_cast<float>(options.fineness))))),
          m_lines(m_columns, m_rows, m_line, options.fineness, m_rays.spread(1 / static_cast<float>(m_columns)))
    {
        const float yaw = m_light.sunYaw * k_degree, up = m_light.sunHeight * k_degree;
        m_sun  = {std::sin(yaw) * std::cos(up), std::cos(yaw) * std::cos(up), std::sin(up)};
        if (options.subjects.empty())
            return;
        std::vector<std::uint8_t> numbers;
        for (const Object& o : scene.objects) {
            const auto at = std::ranges::find(options.subjects, o.name);
            numbers.push_back(at == options.subjects.end() ? std::uint8_t{0} : static_cast<std::uint8_t>(at - options.subjects.begin() + 1));
        }
        for (const std::uint32_t object : scene.parts)
            m_subjects.push_back(object == k_noObject ? std::uint8_t{0} : numbers[object]);
    }

    /// \return Whether it was not stopped.
    bool draw(const Crew& crew, Drawing& out)
    {
        const int rows = std::max(1, static_cast<int>(k_bandRays / static_cast<std::size_t>(m_columns)) / m_options.fineness);
        for (int first = 0; first < m_options.height; first += rows)
            if (!band(crew, first, std::min(m_options.height, first + rows), out))
                return false;
        out.lit = m_lit;
        if (!m_lit)
            std::ranges::fill(out.shade, std::uint8_t{0});
        return true;
    }

    /// \see glbsketch::gapAt()
    [[nodiscard]] std::optional<Gap> gapAt(int x, int y)
    {
        const int          side = m_options.fineness + 1; // the pixel's rays, and the first of the next one's
        std::vector<Point> met;
        for (int b = 0; b < side; ++b)
            for (int a = 0; a < side; ++a)
                met.push_back(look(x * m_options.fineness + a, y * m_options.fineness + b));
        std::optional<Gap> most;
        const auto         take = [&](int from, int to) {
            const Point &p = met[static_cast<std::size_t>(from)], &q = met[static_cast<std::size_t>(to)];
            if (!p.met || !q.met)
                return;
            const Gap g = m_lines.gap(p, q);
            if (!most)
                most = g;
            most->turn = std::max(most->turn, g.turn);
            if (g.step * most->stepOfLine > most->step * g.stepOfLine) {
                most->step       = g.step;
                most->stepOfLine = g.stepOfLine;
            }
        };
        for (int b = 0; b + 1 < side; ++b)
            for (int a = 0; a + 1 < side; ++a) {
                take(b * side + a, b * side + a + 1);
                take(b * side + a, (b + 1) * side + a);
            }
        return most;
    }

private:
    /// The time since it was last called, or since the painter was made, is \p stage's.
    void count(Inside::Time Inside::*stage)
    {
        if (!m_inside)
            return;
        const auto now = std::chrono::steady_clock::now();
        m_inside->*stage += now - m_since;
        m_since = now;
    }

    /// Fills rows \p first to \p last of \p out.
    bool band(const Crew& crew, int first, int last, Drawing& out)
    {
        // A line reaches as far back over the rows above as it is wide, and to find it takes more rows on both sides.
        const int inked = std::max(0, first * m_options.fineness - (m_line - 1)), lines = last * m_options.fineness;
        m_top            = std::max(0, inked - m_lines.reach());
        const int  bottom = std::min(m_rows, lines + m_lines.reach());
        const auto rays   = static_cast<std::size_t>(bottom - m_top) * static_cast<std::size_t>(m_columns);
        m_points.resize(rays);
        m_ink.resize(rays);
        m_grid.resize(m_options.grid ? rays : 0);
        m_whose.resize(m_subjects.empty() ? 0 : rays);
        for (auto* away : {&m_strays, &m_slivers})
            away->resize(pictured() ? rays : 0);
        m_lines.start(m_points, m_top, bottom);
        const bool looked = crew.each(m_top, bottom, [&](int y) {
            for (int x = 0; x < m_columns; ++x)
                m_points[place(x, y)] = look(x, y);
        });
        count(&Inside::looking);
        const bool lined = looked && crew.each(m_top, bottom, [&](int y) { m_lines.compare(y); }) && crew.each(m_top, bottom, [&](int y) { m_lines.findStrays(y); })
               && crew.each(m_top, bottom, [&](int y) { m_lines.mend(y); })
               && crew.each(inked, std::min(m_rows, lines + 1), [&](int y) { m_lines.joinSlivers(y); })
               && crew.each(inked, lines, [&](int y) {
                      m_lines.ink(y, &m_ink[place(0, y)], m_subjects, m_whose.empty() ? nullptr : &m_whose[place(0, y)]);
                      if (m_options.grid)
                          gridRow(y);
                  });
        count(&Inside::lines);
        const bool filled = lined && crew.each(first, last, [&](int y) { fillRow(y, out); })
                            && (!pictured() || (crew.each(inked, lines, [&](int y) { m_lines.takenAway(y, &m_strays[place(0, y)], &m_slivers[place(0, y)]); })
                                                && crew.each(first, last, [&](int y) { tellInside(y); })));
        count(&Inside::pixels);
        return filled;
    }

    /// Where a ray is kept while its band is drawn.
    [[nodiscard]] std::size_t place(int x, int y) const
    {
        return static_cast<std::size_t>(y - m_top) * static_cast<std::size_t>(m_columns) + static_cast<std::size_t>(x);
    }

    /// Of rays.
    void gridRow(int y)
    {
        for (int x = 0; x < m_columns; ++x) {
            const std::size_t at = place(x, y);
            m_grid[at] = (x + 1 < m_columns && onGrid(m_points[at], m_points[at + 1])) || (y + 1 < m_rows && onGrid(m_points[at], m_points[place(x, y + 1)])) ? k_outline : 0;
        }
    }

    [[nodiscard]] bool pictured() const { return m_inside && m_inside->pictures; }

    /// How dark the line of \p marks is that lies over the ray at \p X, \p Y: as wide as lines are.
    [[nodiscard]] int most(const std::vector<std::uint8_t>& marks, int X, int Y) const
    {
        std::uint8_t found = 0;
        for (int b = std::max(m_top, Y - m_line + 1); b <= Y; ++b)
            for (int a = std::max(0, X - m_line + 1); a <= X; ++a)
                found = std::max(found, marks[place(a, b)]);
        return found;
    }

    /// The ray at a pixel's middle.
    [[nodiscard]] const Point& middleOf(int x, int y) const
    {
        const int fine = m_options.fineness;
        return m_points[place(x * fine + fine / 2, y * fine + fine / 2)];
    }

    /// Of pixels: the pictures of Inside.
    void tellInside(int y) const
    {
        const int fine = m_options.fineness;
        for (int x = 0; x < m_options.width; ++x) {
            const auto   pixel = static_cast<std::size_t>(y) * static_cast<std::size_t>(m_options.width) + static_cast<std::size_t>(x);
            const Point& p     = middleOf(x, y);
            m_inside->distance[pixel] = p.met ? p.distance : std::numeric_limits<float>::infinity();
            m_inside->facing[pixel]   = p.normal;
            int strays = 0, slivers = 0;
            for (int Y = y * fine; Y < (y + 1) * fine; ++Y)
                for (int X = x * fine; X < (x + 1) * fine; ++X) {
                    strays += most(m_strays, X, Y);
                    slivers += most(m_slivers, X, Y);
                }
            m_inside->strays[pixel]  = static_cast<std::uint8_t>(strays / (fine * fine));
            m_inside->slivers[pixel] = static_cast<std::uint8_t>(slivers / (fine * fine));
        }
    }

    /// Of pixels.
    void fillRow(int y, Drawing& out) const
    {
        const int   fine = m_options.fineness;
        const float all  = static_cast<float>(fine * fine);
        for (int x = 0; x < m_options.width; ++x) {
            int   inked = 0, dark = 0, gridded = 0;
            float shut = 0;
            for (int Y = y * fine; Y < (y + 1) * fine; ++Y)
                for (int X = x * fine; X < (x + 1) * fine; ++X) {
                    inked += most(m_ink, X, Y);
                    if (m_options.grid)
                        gridded += most(m_grid, X, Y);
                    dark += m_points[place(X, Y)].shade;
                    if (m_options.occlusion)
                        shut += shutIn(X, Y);
                }
            const auto pixel = static_cast<std::size_t>(y) * static_cast<std::size_t>(m_options.width) + static_cast<std::size_t>(x);
            const auto part  = [&](int sum) { return static_cast<std::uint8_t>(std::lround(static_cast<float>(sum) / all)); };
            out.ink[pixel]   = part(inked);
            if (m_options.shade)
                out.shade[pixel] = part(dark);
            if (m_options.occlusion)
                out.occlusion[pixel] = static_cast<std::uint8_t>(std::lround(shut / all * k_dark));
            if (m_options.grid)
                out.grid[pixel] = part(gridded);
            if (!m_subjects.empty())
                tellWhose(x, y, pixel, out);
        }
    }

    /// Whose a pixel is: its surface by the ray at its middle, its line by the darkest over it.
    void tellWhose(int x, int y, std::size_t pixel, Drawing& out) const
    {
        const int    fine   = m_options.fineness;
        const Point& middle = middleOf(x, y);
        out.seen[pixel]     = middle.met ? m_subjects[middle.part] : std::uint8_t{0};
        int dark = 0;
        for (int b = std::max(m_top, y * fine - m_line + 1); b < (y + 1) * fine; ++b)
            for (int a = std::max(0, x * fine - m_line + 1); a < (x + 1) * fine; ++a)
                if (const std::size_t at = place(a, b); m_ink[at] > dark || (m_ink[at] == dark && out.lined[pixel] == 0)) {
                    dark             = m_ink[at];
                    out.lined[pixel] = m_whose[at];
                }
    }

    [[nodiscard]] Point look(int x, int y)
    {
        const Vec3 way = m_rays(2 * (static_cast<float>(x) + 0.5f) / static_cast<float>(m_columns) - 1,
                                1 - 2 * (static_cast<float>(y) + 0.5f) / static_cast<float>(m_rows));
        Point      p;
        Hit        hit;
        if (!m_seen.first(m_from, way, k_farAway, hit))
            return p;
        const Triangle& t = m_scene.triangles[hit.triangle];
        p.met             = true;
        p.flat            = m_scene.flat[hit.triangle] != 0;
        p.part            = t.part;
        p.distance        = hit.distance;
        p.at              = m_from + way * hit.distance;
        const Vec3 flat  = cross(t.corners[1] - t.corners[0], t.corners[2] - t.corners[0]);
        const Vec3 round = t.normals[0] * (1 - hit.u - hit.v) + t.normals[1] * hit.u + t.normals[2] * hit.v;
        p.normal         = unit(length(round) > 0 ? round : flat); // a broken file's may cancel out, and face no way
        // From which side it is seen, the triangle tells: near the rim of a round thing its normals already lean away.
        const float side = dot(flat, way) * dot(flat, p.normal) > 0 ? -1.f : 1.f;
        p.normal         = p.normal * side;
        // From the flat triangle, whole triangles would be dark where the round surface is lit, and the shadow's rim would go in steps.
        if (m_options.shade || m_options.occlusion) {
            const Vec3 from = offSurface(p, p.flat ? Vec3{} : upToRound(t, hit, p.at, side));
            if (m_options.shade)
                p.shade = shadeAt(p, from, t.object);
            if (m_options.occlusion)
                p.shut = lookAround(p, from, (y % k_block) * k_block + x % k_block);
        }
        return p;
    }

    /// Where light is looked for from \p p, whose round surface is \p up from there.
    [[nodiscard]] Vec3 offSurface(const Point& p, Vec3 up) const
    {
        const Vec3 from = p.at + p.normal * k_offSurface;
        // Not to the far side of what it stands in or against: a rock's foot would be dark under the ground.
        const float far = length(up);
        return far < k_offSurface || !m_seen.blocked(from, up * (1 / far), far) ? from + up : from;
    }

    /// Of the ways the ray at \p turn in its block looks from \p from, how many something near by ends.
    [[nodiscard]] std::uint8_t lookAround(const Point& p, Vec3 from, int turn) const
    {
        const Vec3   side = unit(cross(std::fabs(p.normal.z) < k_upright ? Vec3{0, 0, 1} : Vec3{1, 0, 0}, p.normal)), other = cross(p.normal, side);
        std::uint8_t shut = 0;
        for (auto i = static_cast<std::size_t>(turn); i < m_ways.size(); i += k_block * k_block) {
            const Vec3 w = m_ways[i];
            if (m_seen.blocked(from, side * w.x + other * w.y + p.normal * w.z, k_shutIn))
                ++shut;
        }
        return shut;
    }

    /// How shut in the place is that the ray at \p X, \p Y met, 0 to 1, by what the block of rays round it found there.
    [[nodiscard]] float shutIn(int X, int Y) const
    {
        const Point& p = m_points[place(X, Y)];
        if (!p.met)
            return 0;
        int shut = 0, rays = 0;
        for (int b = std::max(m_top, Y - k_block / 2 + 1); b <= std::min(m_rows - 1, Y + k_block / 2); ++b)
            for (int a = std::max(0, X - k_block / 2 + 1); a <= std::min(m_columns - 1, X + k_block / 2); ++a)
                if (const Point& q = m_points[place(a, b)]; q.met && dot(p.normal, q.normal) > k_shareTurn && std::fabs(dot(q.at - p.at, p.normal)) < k_shareStep) {
                    shut += q.shut;
                    ++rays;
                }
        return static_cast<float>(shut) / static_cast<float>(rays * k_waysOfRay);
    }

    /// How dark it is at \p p, on \p object; light is looked for \p from there.
    [[nodiscard]] std::uint8_t shadeAt(const Point& p, Vec3 from, std::uint32_t object)
    {
        const std::size_t all  = m_sources.size() + (m_light.sun ? 1 : 0);
        std::size_t       lit  = m_light.sun && dot(p.normal, m_sun) > k_facing && !m_seen.blocked(from, m_sun, k_farAway) ? 1 : 0;
        for (const Source& s : m_sources) {
            const Vec3  to  = s.at - from;
            const float far = length(to);
            if (s.object == object || (dot(p.normal, to) > k_facing * far && !m_seen.blocked(from, to * (1 / far), far, s.object)))
                ++lit;
        }
        if (lit == 0)
            return k_dark;
        if (!m_lit.load(std::memory_order_relaxed)) // written once, or the threads would wait for one another
            m_lit.store(true, std::memory_order_relaxed);
        return darkness(all - lit, all);
    }

    [[nodiscard]] bool onGrid(const Point& a, const Point& b)
    {
        if (!a.met || !b.met || !a.flat || dot(a.normal, b.normal) < k_oneWay)
            return false;
        const auto square = [every = m_options.gridEvery](float v) { return std::floor(v / every + k_gridShift); };
        return (std::fabs(a.normal.x) < k_gridAxis && square(a.at.x) != square(b.at.x)) || (std::fabs(a.normal.y) < k_gridAxis && square(a.at.y) != square(b.at.y))
               || (std::fabs(a.normal.z) < k_gridAxis && square(a.at.z) != square(b.at.z));
    }

    Inside* const                         m_inside;
    std::chrono::steady_clock::time_point m_since = std::chrono::steady_clock::now(); //!< Before what is shown is found.

    const SceneData&                m_scene;
    const DrawOptions&              m_options;
    const Light&                    m_light;
    const Vec3                      m_from;
    const Rays                      m_rays;
    const std::shared_ptr<const RayTree::Seen> m_kept; //!< The scene may let it go meanwhile.
    const RayTree::Seen&            m_seen;
    const std::vector<Source>       m_sources;
    const std::array<Vec3, k_ways>  m_ways = waysOut();
    const int                       m_columns, m_rows; //!< Of rays.
    const int                       m_line;            //!< In rays.
    LineFinder                      m_lines;
    Vec3                            m_sun;
    std::vector<std::uint8_t>       m_subjects; //!< For each part, the number of the subject it is of; empty when none are asked for.
    std::atomic<bool>               m_lit = false; //!< Something seen is.
    // Of the band being drawn, for each ray:
    int                       m_top = 0; //!< The band's first row of rays.
    std::vector<Point>        m_points;
    std::vector<std::uint8_t> m_ink, m_grid, m_whose, m_strays, m_slivers;
};

[[nodiscard]] unsigned threadsFor(const DrawOptions& options)
{
    return options.threads > 0 ? options.threads : spareThreads();
}

/// \throws std::invalid_argument \see draw()
void refuseWrong(const DrawOptions& options)
{
    if (options.width < 1 || options.height < 1)
        throw std::invalid_argument("glbsketch: a picture has at least one pixel");
    if (options.fineness < 1 || options.fineness > k_finest)
        throw std::invalid_argument("glbsketch: the fineness is from 1 to 8");
    if (!(options.line > 0 && options.line <= k_thickest))
        throw std::invalid_argument("glbsketch: a line is up to 24 pixels wide, and wider than none");
    if (options.grid && !(options.gridEvery > 0 && std::isfinite(options.gridEvery)))
        throw std::invalid_argument("glbsketch: a square of the grid is longer than nothing");
    if (options.subjects.size() > k_mostSubjects)
        throw std::invalid_argument("glbsketch: no more than 255 things are told from the rest");
}

[[nodiscard]] std::optional<Drawing> drawn(const Scene& scene, const Shot& shot, const DrawOptions& options, const std::stop_token& stop, Inside* inside)
{
    refuseWrong(options);
    const auto pixels = static_cast<std::size_t>(options.width) * static_cast<std::size_t>(options.height);
    Drawing    out;
    out.width  = options.width;
    out.height = options.height;
    out.ink.resize(pixels);
    out.shade.resize(options.shade ? pixels : 0);
    out.occlusion.resize(options.occlusion ? pixels : 0);
    out.grid.resize(options.grid ? pixels : 0);
    for (auto* whose : {&out.seen, &out.lined})
        whose->resize(options.subjects.empty() ? 0 : pixels);
    if (inside) {
        const std::size_t told = inside->pictures ? pixels : 0;
        *inside                = {.pictures = inside->pictures, .distance = std::vector<float>(told), .facing = std::vector<Vec3>(told),
                                  .strays = std::vector<std::uint8_t>(told), .slivers = std::vector<std::uint8_t>(told)};
    }
    const bool whole = Painter(scene.data(), shot, options, inside).draw(Crew(threadsFor(options), stop), out);
    return whole ? std::optional<Drawing>(std::move(out)) : std::nullopt;
}

} // namespace

std::optional<Drawing> draw(const Scene& scene, const Shot& shot, const DrawOptions& options, std::stop_token stop)
{
    return drawn(scene, shot, options, stop, nullptr);
}

std::optional<Drawing> draw(const Scene& scene, const Shot& shot, const DrawOptions& options, std::stop_token stop, Inside& inside)
{
    return drawn(scene, shot, options, stop, &inside);
}

std::optional<Gap> gapAt(const Scene& scene, const Shot& shot, const DrawOptions& options, int x, int y)
{
    refuseWrong(options);
    DrawOptions bare = options;
    bare.shade = bare.occlusion = false; // light has no say in lines
    return Painter(scene.data(), shot, bare).gapAt(x, y);
}

std::optional<Seen> seenAt(const Scene& scene, const Shot& shot, float aspect, float x, float y)
{
    const SceneData& data = scene.data();
    const Vec3       way  = Rays(shot.camera, aspect)(2 * x - 1, 1 - 2 * y);
    Hit              hit;
    if (!seenOf(data, drawnMask(data, shot))->first(shot.camera.at, way, k_farAway, hit))
        return std::nullopt;
    return Seen{data.triangles[hit.triangle].object, shot.camera.at + way * hit.distance, hit.distance};
}

} // namespace glbsketch
