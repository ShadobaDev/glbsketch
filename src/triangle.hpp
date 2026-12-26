/**
 * \file src/triangle.hpp
 * \brief A triangle of a scene.
 *
 * SPDX-License-Identifier: MIT
 *
 * \author ShadobaDev <shadobadev@gmail.com>
 * \date 2026-12-25
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#ifndef GLBSKETCH_TRIANGLE_HPP
#define GLBSKETCH_TRIANGLE_HPP

#include <glbsketch/scene.hpp>

#include <array>
#include <cstdint>

namespace glbsketch {

/// A triangle where it stands in the scene. It has a size: those without are not kept.
struct Triangle {
    std::array<Vec3, 3> corners;
    std::array<Vec3, 3> normals; //!< One long, at each corner; the triangle's own where the file gives none.
    std::uint32_t       object = 0; //!< In SceneData::objects.
    std::uint32_t       part   = 0; //!< The piece of a mesh it is of: a line is drawn between two that meet.
};

} // namespace glbsketch

#endif // GLBSKETCH_TRIANGLE_HPP
