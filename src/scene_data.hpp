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
#include <memory>
#include <mutex>
#include <vector>

namespace glbsketch {

/// The tree as it was last looked at. To make it takes a look at every triangle, and while a camera moves it stays the same.
/// ponytail: one; several, when programs look at two pictures of one large scene by turns.
struct LastSeen {
    std::mutex                           lock;
    std::shared_ptr<const RayTree::Seen> seen;
};

/// \see Scene
struct SceneData {
    std::vector<Object>       objects;
    std::vector<Triangle>     triangles;
    std::vector<std::uint8_t> flat; //!< For each triangle, whether it is a piece of a flat face and not of a round one.
    std::vector<std::uint32_t> parts; //!< For each Triangle::part, the object it is of; k_noObject when it has no triangle.
    Box                       box;
    RayTree                   tree; //!< Of all the triangles.
    std::unique_ptr<LastSeen> last = std::make_unique<LastSeen>(); //!< It looks into the tree: to be filled once this stays in its place.
};

} // namespace glbsketch

#endif // GLBSKETCH_SCENE_DATA_HPP
