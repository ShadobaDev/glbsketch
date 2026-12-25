/**
 * \file src/glb_reader.hpp
 * \brief Reads a GLB file into a scene.
 *
 * SPDX-License-Identifier: MIT
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#ifndef GLBSKETCH_GLB_READER_HPP
#define GLBSKETCH_GLB_READER_HPP

#include "scene_data.hpp"

#include <cstddef>
#include <span>

namespace glbsketch {

/// \see Scene::read()
[[nodiscard]] SceneData readGlb(std::span<const std::byte> glb, const Limits& limits);

} // namespace glbsketch

#endif // GLBSKETCH_GLB_READER_HPP
