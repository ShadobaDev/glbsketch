/**
 * \file src/rays.cpp
 * \brief Rays: the three lenses.
 *
 * SPDX-License-Identifier: MIT
 *
 * \author ShadobaDev <shadobadev@gmail.com>
 * \date 2026-12-25
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#include "rays.hpp"

#include "vector_math.hpp"

#include <algorithm>
#include <cmath>

namespace glbsketch {

namespace {

// What a lens can take in, in degrees: a straight one never half a turn.
constexpr float k_narrowest = 1, k_widestStraight = 170, k_widestBent = 360;
constexpr float k_mostLift  = 60; //!< Where moving the picture instead of leaning it ends, in degrees.

constexpr float k_middle = 1e-6f; //!< Nearer to a fisheye's middle than this is the middle.

} // namespace

Axes axesOf(float yaw, float pitch) noexcept
{
    const float y = yaw * k_degree, p = pitch * k_degree;
    const Vec3  ahead{std::sin(y) * std::cos(p), std::cos(y) * std::cos(p), std::sin(p)}, right{std::cos(y), -std::sin(y), 0};
    return {ahead, right, cross(right, ahead)};
}

Rays::Rays(const Camera& camera, float aspect) noexcept
    : m_lens(camera.lens),
      m_half(std::clamp(camera.width, k_narrowest, camera.lens == Lens::Straight ? k_widestStraight : k_widestBent) * k_degree / 2),
      m_cos(std::cos(camera.roll * k_degree)), m_sin(std::sin(camera.roll * k_degree)), m_tall(aspect < 1)
{
    // A panorama wider than tall stands upright as a wall does; the picture is moved along it.
    const bool upright = (m_lens == Lens::Straight && camera.keepVerticals) || (m_lens == Lens::Panorama && !m_tall);
    m_axes             = axesOf(camera.yaw, upright ? 0 : camera.pitch);
    if (upright)
        m_lift = std::tan(std::clamp(camera.pitch, -k_mostLift, k_mostLift) * k_degree);
    const float longer   = std::max(aspect, 1.f), diagonal = std::sqrt(aspect * aspect + 1);
    const float reach    = m_lens == Lens::Straight ? std::tan(m_half) : m_lens == Lens::Panorama ? m_half : 1;
    const float measured = m_lens == Lens::Fisheye ? diagonal : longer;
    m_across             = reach * aspect / measured;
    m_down               = reach / measured;
}

Vec3 Rays::operator()(float x, float y) const noexcept
{
    const float across = x * m_across, down = y * m_down;
    const float X = across * m_cos - down * m_sin, Y = across * m_sin + down * m_cos;
    const auto& [ahead, right, up] = m_axes;
    switch (m_lens) {
    case Lens::Straight: break;
    case Lens::Panorama:
        return m_tall ? unit(ahead * std::cos(Y) + up * std::sin(Y) + right * X)
                      : unit(ahead * std::cos(X) + right * std::sin(X) + up * (Y + m_lift));
    case Lens::Fisheye: {
        const float out = std::sqrt(X * X + Y * Y);
        if (out < k_middle)
            return ahead;
        // Equal areas stay equal: the rim is squeezed less than by equal angles.
        const float angle = 2 * std::asin(std::min(1.f, out * std::sin(m_half / 2)));
        return unit(ahead * std::cos(angle) + (right * X + up * Y) * (std::sin(angle) / out));
    }
    }
    return unit(ahead + right * X + up * (Y + m_lift));
}

float Rays::spread(float step) const noexcept
{
    return (m_lens == Lens::Fisheye ? m_half * m_across : m_across) * 2 * step;
}

} // namespace glbsketch
