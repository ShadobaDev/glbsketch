/**
 * \file src/scene_data.hpp
 * \brief What a Scene holds.
 *
 * SPDX-License-Identifier: MIT
 *
 * \author ShadobaDev <shadobadev@gmail.com>
 * \date 2026-12-25
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#ifndef GLBSKETCH_SCENE_DATA_HPP
#define GLBSKETCH_SCENE_DATA_HPP

#include "ray_tree.hpp"
#include "triangle.hpp"

#include <glbsketch/scene.hpp>

#include <cstdint>
#include <vector>

namespace glbsketch {

/// \see Scene
struct SceneData {
    std::vector<Object>       objects;
    std::vector<Triangle>     triangles;
    std::vector<std::uint8_t> flat; //!< For each triangle, whether it is a piece of a flat face and not of a round one.
    Box                       box;
    RayTree                   tree; //!< Of all the triangles.
};

} // namespace glbsketch

#endif // GLBSKETCH_SCENE_DATA_HPP
