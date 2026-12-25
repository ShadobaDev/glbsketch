/**
 * \file src/camera.cpp
 * \brief Moving a camera.
 *
 * SPDX-License-Identifier: MIT
 *
 * \author ShadobaDev <shadobadev@gmail.com>
 * \date 2026-12-25
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#include <glbsketch/camera.hpp>

#include "rays.hpp"
#include "vector_math.hpp"

#include <algorithm>
#include <cmath>

namespace glbsketch {

namespace {

constexpr float k_leastRoom = 0.05f; //!< Left between a camera and what it comes nearer to, in metres.

} // namespace

Camera walked(Camera camera, float ahead, float right, float up) noexcept
{
    const Axes level = axesOf(camera.yaw, 0);
    camera.at        = camera.at + level.ahead * ahead + level.right * right + level.up * up;
    return camera;
}

Camera turned(Camera camera, float yaw, float pitch) noexcept
{
    camera.yaw   = std::remainder(camera.yaw + yaw, 360.f);
    camera.pitch = std::clamp(camera.pitch + pitch, -k_steepest, k_steepest);
    return camera;
}

Camera orbited(const Camera& camera, Vec3 about, float yaw, float pitch) noexcept
{
    const Axes before = axesOf(camera.yaw, camera.pitch);
    const Vec3 away   = camera.at - about;
    Camera     out    = turned(camera, yaw, pitch);
    const Axes after  = axesOf(out.yaw, out.pitch);
    out.at = about + after.ahead * dot(away, before.ahead) + after.right * dot(away, before.right) + after.up * dot(away, before.up);
    return out;
}

Camera slid(Camera camera, float right, float up) noexcept
{
    const Axes axes = axesOf(camera.yaw, camera.pitch);
    camera.at       = camera.at + axes.right * right + axes.up * up;
    return camera;
}

Camera neared(Camera camera, Vec3 point, float share) noexcept
{
    const Vec3  way  = point - camera.at;
    const float left = length(way);
    if (left > 0)
        camera.at = camera.at + way * (std::min(left * share, std::max(0.f, left - k_leastRoom)) / left);
    return camera;
}

Camera aimed(Camera camera, Vec3 point) noexcept
{
    const Vec3 way = unit(point - camera.at);
    camera.yaw     = std::atan2(way.x, way.y) / k_degree;
    camera.pitch   = std::clamp(std::asin(std::clamp(way.z, -1.f, 1.f)) / k_degree, -k_steepest, k_steepest);
    return camera;
}

} // namespace glbsketch
