/**
 * \file src/scene.cpp
 * \brief Scene: what of it needs no file format.
 *
 * SPDX-License-Identifier: MIT
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#include <glbsketch/scene.hpp>

#include "glb_reader.hpp"
#include "scene_data.hpp"

#include <utility>

namespace glbsketch {

Scene::Scene(std::shared_ptr<const SceneData> data) noexcept : m_data(std::move(data)) {}

Scene Scene::read(std::span<const std::byte> glb, const Limits& limits)
{
    return Scene(std::make_shared<const SceneData>(readGlb(glb, limits)));
}

const std::vector<Object>& Scene::objects() const noexcept
{
    return m_data->objects;
}

std::size_t Scene::triangleCount() const noexcept
{
    return m_data->triangles.size();
}

Box Scene::box() const noexcept
{
    return m_data->box;
}

} // namespace glbsketch
