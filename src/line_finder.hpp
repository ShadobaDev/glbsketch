/**
 * \file src/line_finder.hpp
 * \brief Finds the lines of a picture between what its rays met.
 *
 * SPDX-License-Identifier: MIT
 *
 * \author ShadobaDev <shadobadev@gmail.com>
 * \date 2026-12-26
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#ifndef GLBSKETCH_LINE_FINDER_HPP
#define GLBSKETCH_LINE_FINDER_HPP

#include "inside.hpp"
#include "ray_tree.hpp"

#include <glbsketch/scene.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace glbsketch {

/// What a ray met.
struct Point {
    bool          met = false, flat = false;
    std::uint8_t  shade = 0; //!< How dark it is there.
    std::uint8_t  shut  = 0; //!< How many of the ways looked from there for occlusion end near by.
    std::uint32_t part = 0;
    float         distance = k_farAway;
    Vec3          normal, at;
};

/// How dark a line is: between two things, and an edge within one.
inline constexpr std::uint8_t k_outline = 255, k_crease = 170;

/// Two surfaces face the same way when the cosine of the angle between them is above this.
inline constexpr float k_oneWay = 0.999f;

/**
 * \class LineFinder
 * \brief A line goes between two neighbouring rays that met different things, or one thing on both sides of an edge.
 *
 * Of two lines too near to each other to be seen apart, side by side along what is between them, the weaker is left out:
 * the edge of a skirting board is drawn close by, and far off the board is one line with the wall. An outline always stays.
 *
 * It works on a band of the picture's rays, in steps: each of them for all of the band's rows, in any order and on any
 * thread, before the next one.
 */
class LineFinder {
public:
    /**
     * \param columns, rows Of the whole picture's rays.
     * \param line A line's width in rays.
     * \param fineness Rays to a pixel's side.
     * \param spread How far apart two neighbouring rays look.
     */
    LineFinder(int columns, int rows, int line, int fineness, float spread);

    /// So many rows on each side of a row have a say in its lines.
    [[nodiscard]] int reach() const noexcept;

    /// A new band: the rows from \p top on, before \p bottom. \p points has theirs once compare() is called.
    void start(const std::vector<Point>& points, int top, int bottom);

    void compare(int y);     //!< Step 1.
    void findStrays(int y);  //!< Step 2: rays that met the end of a surface where it lies in another are taken for the one beside them.
    void mend(int y);        //!< Step 3: the lines beside strays.
    void joinSlivers(int y); //!< Step 4: rays between two lines too near to each other are taken for the surface beyond the weaker one.
    /// Step 5: for each ray, how dark the line is to the next one or the one below; and in \p whose, if there is one, whose it is,
    /// by the number \p numbers has for each part.
    void ink(int y, std::uint8_t* row, const std::vector<std::uint8_t>& numbers, std::uint8_t* whose) const;
    /// With step 5: for each ray, how dark the line was that step 3 took away, and step 4.
    void takenAway(int y, std::uint8_t* strays, std::uint8_t* slivers) const;

    /// How near two neighbours that met something are to having a line between them.
    [[nodiscard]] Gap gap(const Point& a, const Point& b) const noexcept;

private:
    /// Rays side by side in a row or a column with no line between them, and a line at both ends.
    struct Run {
        bool across = true;
        int  x = 0, y = 0; //!< The first.
        int  count = 0;    //!< 0: more than a sliver has, or it goes on past the band.

        [[nodiscard]] int xAt(int i) const noexcept { return across ? x + i : x; }
        [[nodiscard]] int yAt(int i) const noexcept { return across ? y : y + i; }
    };
    /// Runs that go on from one another, and the lines along both their ends.
    struct Strip {
        struct Line {
            float weight = 0;            //!< How much it matters: the farther one side stands before the other, the more.
            int   steps = 0, nearer = 0; //!< At so many runs there is a step there, and what is beyond stands before them.
        };
        int  runs = 0, rays = 0;
        Line before, after;
    };

    [[nodiscard]] std::size_t place(int x, int y) const noexcept;
    [[nodiscard]] std::size_t stepOf(bool across) const noexcept;
    /// What the ray kept at \p at met, strays put right.
    [[nodiscard]] const Point& met(std::size_t at) const { return (*m_points)[m_met[at]]; }

    [[nodiscard]] std::uint8_t between(const Point& a, const Point& b) const noexcept;
    [[nodiscard]] bool         apart(const Point& a, const Point& b, float off) const noexcept;

    /// The line to be drawn between the rays kept at \p at and \p next, where \p found was before slivers were joined.
    [[nodiscard]] std::uint8_t drawn(std::size_t at, std::size_t next, std::uint8_t found) const;

    [[nodiscard]] std::uint8_t ownerOf(const Point& a, const Point& b, const std::vector<std::uint8_t>& numbers) const noexcept;

    [[nodiscard]] std::optional<std::size_t> strayTo(std::size_t at, bool across) const;

    [[nodiscard]] Run                                   runAt(int x, int y, bool across) const;
    [[nodiscard]] std::pair<std::size_t, std::size_t>   endsOf(const Run& run) const noexcept; //!< The rays before and after it.
    [[nodiscard]] std::optional<std::uint32_t>          beyond(const Run& run) const;
    void                                                add(Strip& strip, const Run& run) const;
    void                                                follow(Run run, int way, Strip& strip) const;

    int   m_columns, m_rows, m_line;
    int   m_narrow; //!< What is between two lines and has no more rays than this is a sliver.
    float m_step;   //!< A share of the distance: less is no step.

    // Of the band:
    const std::vector<Point>*  m_points = nullptr;
    int                        m_top = 0, m_bottom = 0;
    std::vector<std::uint8_t>  m_right, m_down; //!< The line to the next ray, and to the one below.
    std::vector<std::uint32_t> m_met, m_taken;  //!< Whose surface a ray is taken for: its own, but for strays, and in a sliver.
};

} // namespace glbsketch

#endif // GLBSKETCH_LINE_FINDER_HPP
