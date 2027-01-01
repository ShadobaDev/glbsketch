/**
 * \file src/inside.hpp
 * \brief What a drawing tells of how it was made, for whoever develops glbsketch.
 *
 * It includes only what every program may, so that a tool built from these sources can read it. None of it is promised: it may change
 * in any version.
 *
 * SPDX-License-Identifier: MIT
 *
 * \author ShadobaDev <shadobadev@gmail.com>
 * \date 2027-01-01
 *
 * \copyright Copyright (c) 2027 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#ifndef GLBSKETCH_INSIDE_HPP
#define GLBSKETCH_INSIDE_HPP

#include <glbsketch/drawing.hpp>

#include <chrono>
#include <cstdint>
#include <optional>
#include <stop_token>
#include <vector>

namespace glbsketch {

/// How one picture was drawn.
struct Inside {
    using Time = std::chrono::steady_clock::duration;

    bool pictures = false; //!< Set before drawing: whether the parts below are wanted too. Filling them counts in `pixels`.

    Time looking{}; //!< What each ray meets, and the shadow and the occlusion there; also finding what is shown at all.
    Time lines{};   //!< Finding the lines, and the grid.
    Time pixels{};  //!< Gathering the rays into the picture, and each place's occlusion from the rays round it.

    // Row by row from the top, as the parts of Drawing.
    std::vector<float> distance; //!< Metres from the camera to what the ray at the pixel's middle met; infinity where that is nothing.
    std::vector<Vec3>  facing;   //!< The way that surface faces, one long, towards the camera; no length where there is nothing.
    std::vector<std::uint8_t> strays;  //!< Lines taken away with a ray that met the end of a surface where it lies in another.
    std::vector<std::uint8_t> slivers; //!< Lines taken away for being too near to a stronger one.
};

/// As the public draw(), the same picture, and \p inside is filled. Stopped, it leaves \p inside half filled.
[[nodiscard]] std::optional<Drawing> draw(const Scene& scene, const Shot& shot, const DrawOptions& options, std::stop_token stop, Inside& inside);

/// How near one surface is to having a line on it. Two things that are not one wall have a line between them whatever this says.
struct Gap {
    float turn       = 0; //!< Degrees between the ways two neighbouring rays' surfaces face.
    float turnOfLine = 0; //!< From so many on there is a line.
    float step       = 0; //!< Metres one stands before the other.
    float stepOfLine = 0; //!< Past so many there is a line; the more the farther away.
};

/// The greatest turn and the greatest step, for its limit, between neighbouring rays of the pixel at \p x, \p y and the next ones.
/// \return Nothing where no two of them met anything.
[[nodiscard]] std::optional<Gap> gapAt(const Scene& scene, const Shot& shot, const DrawOptions& options, int x, int y);

} // namespace glbsketch

#endif // GLBSKETCH_INSIDE_HPP
