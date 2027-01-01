/**
 * \file include/glbsketch/drawing.hpp
 * \brief Draws a shot, and tells what is at a point of its picture.
 *
 * SPDX-License-Identifier: MIT
 *
 * \author ShadobaDev <shadobadev@gmail.com>
 * \date 2026-12-25
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#ifndef GLBSKETCH_DRAWING_HPP
#define GLBSKETCH_DRAWING_HPP

#include <glbsketch/scene.hpp>
#include <glbsketch/shot.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <stop_token>
#include <string>
#include <vector>

namespace glbsketch {

/// How a picture is drawn. The defaults are for one to keep; `fineness = 1` for one that is gone in a moment.
struct DrawOptions {
    int      width    = 1600; //!< In pixels.
    int      height   = 900;
    int      fineness = 2;     //!< So many rays across a pixel and down it, 1 to 8: more are smoother, and slower by their square.
    float    line     = 1.5f;  //!< The lines' width in pixels.
    bool     shade    = true;
    bool     grid     = false; //!< The perspective grid, on the flat surfaces.
    unsigned threads  = 0;     //!< 0: as many as the computer has, but for two.
    float    gridEvery = 0.5f; //!< Metres to a square of the grid.
    /// Things to be told from the rest of the picture, by name, whichever their version; at most 255. \see Drawing::seen
    std::vector<std::string> subjects = {};
    bool occlusion = false; //!< How shut in each place is: \see Drawing::occlusion. Several times slower, so not for while the camera moves.
};

/**
 * \brief A picture as its parts, to be coloured by the program: how much of each is on a pixel, 0 to 255.
 *
 * Row by row from the top, a byte to a pixel. A part not asked for is empty.
 *
 * With DrawOptions::subjects, two more say whose a pixel is: 1 is the first subject, 2 the second, 0 none of them. They have no
 * shades between: the edge of a subject lies under its line.
 */
struct Drawing {
    int                       width = 0, height = 0;
    std::vector<std::uint8_t> ink;   //!< The lines.
    std::vector<std::uint8_t> shade; //!< The shadow. None at all where nothing is lit: \see lit
    /// How much of what is round a place is shut off by something within a metre, whatever the lights do: 0 in the open, some 128 where
    /// a floor meets a wall. How strongly it is shown is the program's.
    std::vector<std::uint8_t> occlusion;
    std::vector<std::uint8_t> grid;
    std::vector<std::uint8_t> seen;  //!< Whose surface is there.
    /// Whose line is there. One between two things is the nearer one's; where they only touch, as a foot and the floor, the subject's.
    std::vector<std::uint8_t> lined;
    /// Whether any light reaches anything in the picture, when the shade is asked for. In a closed room with no light in it none does:
    /// it would be dark all over, and is drawn without shadow instead.
    bool lit = false;
};

/**
 * \brief Draws \p shot of \p scene.
 *
 * The same scene, shot and options give the same picture, however many threads draw it.
 *
 * \param stop Asked to stop, it gives up within a few rows: the camera has moved on.
 * \return Nothing when it was stopped.
 * \throws std::invalid_argument for a size, fineness, line or grid that cannot be drawn, and for too many subjects.
 */
[[nodiscard]] std::optional<Drawing> draw(const Scene& scene, const Shot& shot, const DrawOptions& options, std::stop_token stop = {});

/// What is at a point of a picture.
struct Seen {
    std::size_t object = 0;   //!< Its place in Scene::objects().
    Vec3        point;        //!< Where on it.
    float       distance = 0; //!< From the camera, in metres.
};

/**
 * \class View
 * \brief A shot, to be asked what is at many points of its picture.
 *
 * Making one goes through the whole scene, some 0.3 s for ten million triangles; asking it then costs next to nothing. So it is
 * kept while the shot stays. A copy shares what was made, and it may be asked from several threads at once.
 */
class View {
public:
    View(const Scene& scene, const Shot& shot, float aspect); //!< \p aspect: the picture's width by its height.

    /// What is at (\p x, \p y) of the picture, from 0, 0 at the upper left to 1, 1.
    [[nodiscard]] std::optional<Seen> at(float x, float y) const;

private:
    struct Data;

    std::shared_ptr<const Data> m_data;
};

/// What a View of \p shot has at (\p x, \p y), for one who asks once.
[[nodiscard]] std::optional<Seen> seenAt(const Scene& scene, const Shot& shot, float aspect, float x, float y);

} // namespace glbsketch

#endif // GLBSKETCH_DRAWING_HPP
