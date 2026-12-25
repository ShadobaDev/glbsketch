/**
 * \file src/drawing.cpp
 * \brief Draws a shot: a ray for each point, then a line where neighbours disagree.
 *
 * SPDX-License-Identifier: MIT
 *
 * \author ShadobaDev <shadobadev@gmail.com>
 * \date 2026-12-25
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#include <glbsketch/drawing.hpp>

#include "rays.hpp"
#include "scene_data.hpp"
#include "shot_objects.hpp"
#include "vector_math.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <exception>
#include <mutex>
#include <stdexcept>
#include <string_view>
#include <thread>

namespace glbsketch {

namespace {

constexpr int k_finest = 8;

/// A picture is drawn in bands of so many rays, each held whole while it is drawn (some 160 MB): a tall picture would
/// take gigabytes at once.
constexpr std::size_t k_bandRays = 4'000'000;

constexpr float k_thickest = 24; //!< A line, in pixels.

constexpr std::uint8_t k_outline = 255, k_crease = 170; //!< How dark a line is: between two things, and an edge within one.

// Two neighbours, by the angle between their surfaces (its cosine).
constexpr float k_bent = 0.85f;    //!< Below: an edge.
constexpr float k_oneWay = 0.999f; //!< Above: they face the same way.

/// One stands before the other when the step between them is this many times what the picture's own slant explains.
constexpr float k_steps     = 12;
constexpr float k_leastStep = 0.006f; //!< A share of the distance, below which it is no step.
constexpr float k_onePlane  = 0.002f; //!< Metres: two flat faces nearer than this to one plane are one wall, and no line parts them.

constexpr float k_offSurface = 0.003f; //!< Metres: a shadow is looked for from this much above a surface.
constexpr float k_facing     = 0.05f;  //!< Light this slanting (a cosine) reaches nothing.
constexpr float k_beforeLamp = 0.02f;  //!< Metres: the lamp's own shade does not stand in its light.
constexpr float k_underLamp  = 0.04f, k_underCeiling = 0.4f;

constexpr float k_gridEvery = 0.5f;   //!< Metres.
constexpr float k_gridShift = 1e-3f;  //!< So that a floor at exactly a line's height does not flicker between two.
constexpr float k_gridAxis  = 0.5f;   //!< A surface has the lines of the axes it does not face.

constexpr std::string_view k_lampName = "lamp";

/// What a ray met.
struct Point {
    bool          met = false, flat = false, lit = true;
    std::uint32_t part = 0;
    float         distance = k_farAway;
    Vec3          normal, at;
};

[[nodiscard]] Vec3 lampOf(const SceneData& scene, const Light& light)
{
    if (light.lampAt)
        return *light.lampAt;
    for (const Object& o : scene.objects)
        if (o.name == k_lampName)
            return {(o.box.low.x + o.box.high.x) / 2, (o.box.low.y + o.box.high.y) / 2, o.box.low.z - k_underLamp};
    const Box& b = scene.box;
    return {(b.low.x + b.high.x) / 2, (b.low.y + b.high.y) / 2, b.high.z - k_underCeiling};
}

/// Threads that share out rows among themselves, one at a time: some rows take much longer than others.
class Crew {
public:
    Crew(unsigned size, const std::stop_token& stop) : m_size(size), m_stop(stop) {}

    /// Calls \p row for each from \p first on, before \p last. \return Whether it was not stopped. What a row throws is thrown.
    template <class Row>
    bool each(int first, int last, const Row& row) const
    {
        std::atomic<int>   next = first;
        std::exception_ptr failed;
        std::mutex         failing;
        const auto         work = [&] {
            try {
                for (int y; !m_stop.stop_requested() && (y = next++) < last;)
                    row(y);
            } catch (...) {
                const std::scoped_lock lock(failing);
                failed = std::current_exception();
                next   = last;
            }
        };
        {
            std::vector<std::jthread> others;
            for (unsigned i = 1; i < std::min(m_size, static_cast<unsigned>(last - first)); ++i)
                others.emplace_back(work);
            work();
        }
        if (failed)
            std::rethrow_exception(failed);
        return !m_stop.stop_requested();
    }

private:
    unsigned               m_size;
    const std::stop_token& m_stop;
};

/// Draws one picture, a band at a time.
class Painter {
public:
    Painter(const SceneData& scene, const Shot& shot, const DrawOptions& options)
        : m_scene(scene), m_options(options), m_light(shot.light), m_from(shot.camera.at),
          m_rays(shot.camera, static_cast<float>(options.width) / static_cast<float>(options.height)), m_seen(scene.tree, drawnMask(scene, shot)),
          m_lamp(lampOf(scene, shot.light)), m_columns(options.width * options.fineness), m_rows(options.height * options.fineness),
          m_line(std::max(1, static_cast<int>(std::lround(options.line * static_cast<float>(options.fineness)))))
    {
        const float yaw = m_light.sunYaw * k_degree, up = m_light.sunHeight * k_degree;
        m_sun  = {std::sin(yaw) * std::cos(up), std::cos(yaw) * std::cos(up), std::sin(up)};
        m_step = std::max(k_steps * m_rays.spread(1 / static_cast<float>(m_columns)), k_leastStep);
    }

    /// \return Whether it was not stopped.
    bool draw(const Crew& crew, Drawing& out)
    {
        const int rows = std::max(1, static_cast<int>(k_bandRays / static_cast<std::size_t>(m_columns)) / m_options.fineness);
        for (int first = 0; first < m_options.height; first += rows)
            if (!band(crew, first, std::min(m_options.height, first + rows), out))
                return false;
        return true;
    }

private:
    /// Fills rows \p first to \p last of \p out.
    bool band(const Crew& crew, int first, int last, Drawing& out)
    {
        // A line is as wide as it reaches back over the rows above, and needs the row below to be found.
        m_top            = std::max(0, first * m_options.fineness - (m_line - 1));
        const int lines  = last * m_options.fineness, bottom = std::min(m_rows, lines + 1);
        const auto count = static_cast<std::size_t>(bottom - m_top) * static_cast<std::size_t>(m_columns);
        m_points.resize(count);
        m_ink.assign(count, 0);
        m_grid.assign(m_options.grid ? count : 0, 0);
        return crew.each(m_top, bottom, [&](int y) {
            for (int x = 0; x < m_columns; ++x)
                m_points[place(x, y)] = look(x, y);
        }) && crew.each(m_top, lines, [&](int y) { findLines(y); }) && crew.each(first, last, [&](int y) { fillRow(y, out); });
    }

    /// Where a ray is kept while its band is drawn.
    [[nodiscard]] std::size_t place(int x, int y) const
    {
        return static_cast<std::size_t>(y - m_top) * static_cast<std::size_t>(m_columns) + static_cast<std::size_t>(x);
    }

    /// Of a row of rays.
    void findLines(int y)
    {
        for (int x = 0; x < m_columns; ++x) {
            const std::size_t at = place(x, y);
            for (const std::size_t next : {x + 1 < m_columns ? place(x + 1, y) : at, y + 1 < m_rows ? place(x, y + 1) : at}) {
                m_ink[at] = std::max(m_ink[at], between(m_points[at], m_points[next]));
                if (m_options.grid && onGrid(m_points[at], m_points[next]))
                    m_grid[at] = k_outline;
            }
        }
    }

    /// Of pixels.
    void fillRow(int y, Drawing& out) const
    {
        const int   fine = m_options.fineness;
        const float all  = static_cast<float>(fine * fine);
        const auto  most = [&](const std::vector<std::uint8_t>& marks, int X, int Y) {
            std::uint8_t found = 0;
            for (int b = std::max(m_top, Y - m_line + 1); b <= Y; ++b)
                for (int a = std::max(0, X - m_line + 1); a <= X; ++a)
                    found = std::max(found, marks[place(a, b)]);
            return static_cast<int>(found);
        };
        for (int x = 0; x < m_options.width; ++x) {
            int inked = 0, dark = 0, gridded = 0;
            for (int Y = y * fine; Y < (y + 1) * fine; ++Y)
                for (int X = x * fine; X < (x + 1) * fine; ++X) {
                    inked += most(m_ink, X, Y);
                    if (m_options.grid)
                        gridded += most(m_grid, X, Y);
                    dark += m_points[place(X, Y)].lit ? 0 : k_outline;
                }
            const auto pixel = static_cast<std::size_t>(y) * static_cast<std::size_t>(m_options.width) + static_cast<std::size_t>(x);
            const auto part  = [&](int sum) { return static_cast<std::uint8_t>(std::lround(static_cast<float>(sum) / all)); };
            out.ink[pixel]   = part(inked);
            if (m_options.shade)
                out.shade[pixel] = part(dark);
            if (m_options.grid)
                out.grid[pixel] = part(gridded);
        }
    }

    [[nodiscard]] Point look(int x, int y) const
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
        p.normal          = unit(t.normals[0] * (1 - hit.u - hit.v) + t.normals[1] * hit.u + t.normals[2] * hit.v);
        if (dot(p.normal, way) > 0) // seen from behind
            p.normal = p.normal * -1;
        if (m_options.shade)
            p.lit = lit(p);
        return p;
    }

    [[nodiscard]] bool lit(const Point& p) const
    {
        const Vec3 from = p.at + p.normal * k_offSurface;
        if (m_light.sun && dot(p.normal, m_sun) > k_facing && !m_seen.blocked(from, m_sun, k_farAway))
            return true;
        if (!m_light.lamp)
            return false;
        const Vec3  to  = m_lamp - from;
        const float far = length(to);
        return dot(p.normal, to) > k_facing * far && !m_seen.blocked(from, to * (1 / far), far - k_beforeLamp);
    }

    /// The line between two neighbours.
    [[nodiscard]] std::uint8_t between(const Point& a, const Point& b) const
    {
        if (!a.met || !b.met)
            return a.met != b.met ? k_outline : 0;
        const Vec3  apart = b.at - a.at;
        const float near = std::min(a.distance, b.distance), off = std::max(std::fabs(dot(apart, a.normal)), std::fabs(dot(apart, b.normal)));
        const float alike = dot(a.normal, b.normal);
        if (off > m_step * near && length(apart) > 2 * m_step * near)
            return k_outline; // one stands before the other
        if (a.part != b.part)
            return a.flat && b.flat && alike > k_oneWay && off < k_onePlane ? 0 : k_outline;
        return alike < k_bent ? k_crease : 0;
    }

    [[nodiscard]] static bool onGrid(const Point& a, const Point& b)
    {
        if (!a.met || !b.met || !a.flat || dot(a.normal, b.normal) < k_oneWay)
            return false;
        const auto square = [](float v) { return std::floor(v / k_gridEvery + k_gridShift); };
        return (std::fabs(a.normal.x) < k_gridAxis && square(a.at.x) != square(b.at.x)) || (std::fabs(a.normal.y) < k_gridAxis && square(a.at.y) != square(b.at.y))
               || (std::fabs(a.normal.z) < k_gridAxis && square(a.at.z) != square(b.at.z));
    }

    const SceneData&                m_scene;
    const DrawOptions&              m_options;
    const Light&                    m_light;
    const Vec3                      m_from;
    const Rays                      m_rays;
    const RayTree::Seen             m_seen;
    const Vec3                      m_lamp;
    const int                       m_columns, m_rows; //!< Of rays.
    const int                       m_line;            //!< In rays.
    Vec3                            m_sun;
    float                           m_step;
    // Of the band being drawn, for each ray:
    int                       m_top = 0; //!< The band's first row of rays.
    std::vector<Point>        m_points;
    std::vector<std::uint8_t> m_ink, m_grid;
};

[[nodiscard]] unsigned threadsFor(const DrawOptions& options)
{
    constexpr unsigned k_leftFree = 2; // for the program's window and the rest of the computer
    const unsigned     there      = std::thread::hardware_concurrency();
    return options.threads > 0 ? options.threads : there > k_leftFree ? there - k_leftFree : 1;
}

} // namespace

std::optional<Drawing> draw(const Scene& scene, const Shot& shot, const DrawOptions& options, std::stop_token stop)
{
    if (options.width < 1 || options.height < 1)
        throw std::invalid_argument("glbsketch: a picture has at least one pixel");
    if (options.fineness < 1 || options.fineness > k_finest)
        throw std::invalid_argument("glbsketch: the fineness is from 1 to 8");
    if (!(options.line > 0 && options.line <= k_thickest))
        throw std::invalid_argument("glbsketch: a line is up to 24 pixels wide, and wider than none");

    const auto pixels = static_cast<std::size_t>(options.width) * static_cast<std::size_t>(options.height);
    Drawing    out{options.width, options.height, std::vector<std::uint8_t>(pixels), std::vector<std::uint8_t>(options.shade ? pixels : 0),
                std::vector<std::uint8_t>(options.grid ? pixels : 0)};
    const bool whole = Painter(scene.data(), shot, options).draw(Crew(threadsFor(options), stop), out);
    return whole ? std::optional<Drawing>(std::move(out)) : std::nullopt;
}

std::optional<Seen> seenAt(const Scene& scene, const Shot& shot, float aspect, float x, float y)
{
    const SceneData& data = scene.data();
    const Vec3       way  = Rays(shot.camera, aspect)(2 * x - 1, 1 - 2 * y);
    Hit              hit;
    if (!RayTree::Seen(data.tree, drawnMask(data, shot)).first(shot.camera.at, way, k_farAway, hit))
        return std::nullopt;
    return Seen{data.triangles[hit.triangle].object, shot.camera.at + way * hit.distance, hit.distance};
}

} // namespace glbsketch
