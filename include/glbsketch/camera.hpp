/**
 * \file include/glbsketch/camera.hpp
 * \brief A camera: where it stands, how it looks, and how it is moved.
 *
 * SPDX-License-Identifier: MIT
 *
 * \author ShadobaDev <shadobadev@gmail.com>
 * \date 2026-12-25
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#ifndef GLBSKETCH_CAMERA_HPP
#define GLBSKETCH_CAMERA_HPP

#include <glbsketch/scene.hpp>

namespace glbsketch {

/// How the world is laid on the picture.
enum class Lens {
    Straight, //!< Straight lines stay straight: one, two or three vanishing points, by where it looks.
    Panorama, //!< Bent round the camera along the picture's longer side: four points.
    Fisheye,  //!< Bent both ways: five points.
};

/// Where a camera stands and what it takes in. Angles are in degrees.
struct Camera {
    Vec3  at;
    float yaw   = 0;  //!< 0 looks along y, 90 along x: to the right is more.
    float pitch = 0;  //!< Above level is more.
    float roll  = 0;  //!< The picture leans to the left as it grows.
    Lens  lens  = Lens::Straight;
    float width = 60; //!< What is taken in along the picture's longer side; of a fisheye, along its diagonal.
    /// Straight lens only: looking up or down moves the picture instead of leaning the walls.
    bool keepVerticals = false;
};

/// The farthest a camera looks up or down: past it, right and left change places.
inline constexpr float k_steepest = 88;

/// \name Moving a camera
/// Each gives the camera moved, in metres and degrees. How fast, and on what key, is the program's.
/// \{
/// Walks: ahead and to the right along the floor, whatever the pitch, and straight up.
[[nodiscard]] Camera walked(Camera camera, float ahead, float right, float up) noexcept;
/// Turns its head where it stands.
[[nodiscard]] Camera turned(Camera camera, float yaw, float pitch) noexcept;
/// Goes round \p about, which stays where it is in the picture.
[[nodiscard]] Camera orbited(const Camera& camera, Vec3 about, float yaw, float pitch) noexcept;
/// Slides along the picture: what is at one place comes to another without turning.
[[nodiscard]] Camera slid(Camera camera, float right, float up) noexcept;
/// Comes nearer to \p point by \p share of the way, never through it; below zero, goes away from it.
[[nodiscard]] Camera neared(Camera camera, Vec3 point, float share) noexcept;
/// Looks at \p point from where it stands.
[[nodiscard]] Camera aimed(Camera camera, Vec3 point) noexcept;
/// \}

} // namespace glbsketch

#endif // GLBSKETCH_CAMERA_HPP
