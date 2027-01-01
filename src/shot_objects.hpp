/**
 * \file src/shot_objects.hpp
 * \brief Which objects a shot draws, as the drawing needs them.
 *
 * SPDX-License-Identifier: MIT
 *
 * \author ShadobaDev <shadobadev@gmail.com>
 * \date 2026-12-25
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#ifndef GLBSKETCH_SHOT_OBJECTS_HPP
#define GLBSKETCH_SHOT_OBJECTS_HPP

#include "scene_data.hpp"

#include <glbsketch/shot.hpp>

#include <cstddef>
#include <map>
#include <memory>
#include <string_view>

namespace glbsketch {

/// Of each thing, hidden or not, the object that is its version in \p shot. The names are the scene's.
[[nodiscard]] std::map<std::string_view, std::size_t> versionsOf(const SceneData& scene, const Shot& shot);

/// For each object, whether \p shot draws it. \see drawnObjects()
[[nodiscard]] Mask drawnMask(const SceneData& scene, const Shot& shot);

/// The tree with the objects of \p mask to be seen: the last one, if it was of the same.
[[nodiscard]] std::shared_ptr<const RayTree::Seen> seenOf(const SceneData& scene, const Mask& mask);

/// Leaves out of \p mask the objects \p p is inside of: in their material, not in a room they are the walls of.
void dropAround(const SceneData& scene, Vec3 p, Mask& mask);

} // namespace glbsketch

#endif // GLBSKETCH_SHOT_OBJECTS_HPP
