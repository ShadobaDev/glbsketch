/**
 * \file src/rays.hpp
 * \brief The way each point of a picture looks.
 *
 * SPDX-License-Identifier: MIT
 *
 * \author ShadobaDev <shadobadev@gmail.com>
 * \date 2026-12-25
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#ifndef GLBSKETCH_RAYS_HPP
#define GLBSKETCH_RAYS_HPP

#include <glbsketch/camera.hpp>

namespace glbsketch {

constexpr float k_degree = 3.14159265358979f / 180;

/// The camera's own directions: ahead, to its right and up, square to one another.
struct Axes {
    Vec3 ahead, right, up;
};
[[nodiscard]] Axes axesOf(float yaw, float pitch) noexcept; //!< In degrees.

/**
 * \class Rays
 * \brief A camera and a picture's proportions, as the ray through each of its points.
 */
class Rays {
public:
    Rays(const Camera& camera, float aspect) noexcept;

    /// The way the point looks, one long; \p x and \p y from -1 to 1, right and up.
    [[nodiscard]] Vec3 operator()(float x, float y) const noexcept;
    /// How far apart two points look that are \p step of the picture's width from each other, about its middle.
    [[nodiscard]] float spread(float step) const noexcept;

private:
    Axes  m_axes;
    Lens  m_lens;
    float m_half;                   //!< Half of what the camera takes in, in radians.
    float m_across = 1, m_down = 1; //!< Half of the picture's sides, where the lens lays it.
    float m_lift   = 0;             //!< How far the picture is moved up instead of looking there.
    float m_cos, m_sin;             //!< Of the roll.
    bool  m_tall;
};

} // namespace glbsketch

#endif // GLBSKETCH_RAYS_HPP
