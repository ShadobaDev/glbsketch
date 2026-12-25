/**
 * \file src/vector_math.hpp
 * \brief The arithmetic of Vec3 and Box.
 *
 * SPDX-License-Identifier: MIT
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#ifndef GLBSKETCH_VECTOR_MATH_HPP
#define GLBSKETCH_VECTOR_MATH_HPP

#include <glbsketch/scene.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace glbsketch {

[[nodiscard]] constexpr Vec3 operator+(Vec3 a, Vec3 b) noexcept { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
[[nodiscard]] constexpr Vec3 operator-(Vec3 a, Vec3 b) noexcept { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
[[nodiscard]] constexpr Vec3 operator*(Vec3 a, float s) noexcept { return {a.x * s, a.y * s, a.z * s}; }

[[nodiscard]] constexpr float dot(Vec3 a, Vec3 b) noexcept { return a.x * b.x + a.y * b.y + a.z * b.z; }
[[nodiscard]] constexpr Vec3 cross(Vec3 a, Vec3 b) noexcept
{
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

[[nodiscard]] inline float length(Vec3 a) noexcept { return std::sqrt(dot(a, a)); }

/// \p a one long; a vector with no length as it is.
[[nodiscard]] inline Vec3 unit(Vec3 a) noexcept
{
    const float l = length(a);
    return l > 0 ? a * (1 / l) : a;
}

/// A box round nothing: any point grows it to itself.
[[nodiscard]] constexpr Box emptyBox() noexcept
{
    constexpr float far = std::numeric_limits<float>::infinity();
    return {{far, far, far}, {-far, -far, -far}};
}

constexpr void grow(Box& box, Vec3 p) noexcept
{
    box.low  = {std::min(box.low.x, p.x), std::min(box.low.y, p.y), std::min(box.low.z, p.z)};
    box.high = {std::max(box.high.x, p.x), std::max(box.high.y, p.y), std::max(box.high.z, p.z)};
}

} // namespace glbsketch

#endif // GLBSKETCH_VECTOR_MATH_HPP
