/**
 * \file src/scene_data.hpp
 * \brief What a Scene holds.
 *
 * SPDX-License-Identifier: MIT
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#ifndef GLBSKETCH_SCENE_DATA_HPP
#define GLBSKETCH_SCENE_DATA_HPP

#include <glbsketch/scene.hpp>

#include <array>
#include <cstdint>
#include <vector>

namespace glbsketch {

/// A triangle where it stands in the scene. It has a size: those without are not kept.
struct Triangle {
    std::array<Vec3, 3> corners;
    std::array<Vec3, 3> normals; //!< One long, at each corner; the triangle's own where the file gives none.
    std::uint32_t       object = 0; //!< In SceneData::objects.
    std::uint32_t       part   = 0; //!< The piece of a mesh it is of: a line is drawn between two that meet.
};

/// \see Scene
struct SceneData {
    std::vector<Object>   objects;
    std::vector<Triangle> triangles;
    Box                   box;
};

} // namespace glbsketch

#endif // GLBSKETCH_SCENE_DATA_HPP
