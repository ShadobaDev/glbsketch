/**
 * \file src/shot_objects.cpp
 * \brief Versions, hidden things, and those the camera stands in.
 *
 * SPDX-License-Identifier: MIT
 *
 * \author ShadobaDev <shadobadev@gmail.com>
 * \date 2026-12-25
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#include "shot_objects.hpp"

#include "vector_math.hpp"

#include <algorithm>
#include <array>

namespace glbsketch {

namespace {

/// Ways to look for a surface in, along no wall there is likely to be. Two of three decide: one may slip through a seam.
const std::array<Vec3, 3> k_ways{unit({.31f, .17f, .93f}), unit({-.83f, .41f, .37f}), unit({.23f, -.89f, -.39f})};
constexpr int             k_enough = 2;

} // namespace

void dropAround(const SceneData& scene, Vec3 p, Mask& mask)
{
    // Of a closed part, a ray from inside crosses the surface an odd number of times.
    std::map<std::uint32_t, std::array<std::uint32_t, k_ways.size()>> met; // by part
    std::vector<std::uint32_t>                                        near;
    for (std::size_t k = 0; k < k_ways.size(); ++k) {
        near.clear();
        scene.tree.passing(p, k_ways[k], near);
        for (const std::uint32_t i : near) {
            const Triangle& t = scene.triangles[i];
            if (!mask[t.object])
                continue;
            const Vec3  second = t.corners[1] - t.corners[0], third = t.corners[2] - t.corners[0], s = p - t.corners[0];
            const Vec3  w = cross(s, second), q = cross(k_ways[k], third);
            const float slant = dot(second, q);
            const float u = dot(s, q) / slant, v = dot(k_ways[k], w) / slant;
            // Along its plane, these are no numbers or too large, and it is not crossed.
            if (u >= 0 && v >= 0 && u + v <= 1 && dot(third, w) / slant > 0)
                ++met[t.part][k];
        }
    }
    for (const auto& [part, crossings] : met)
        if (std::ranges::count_if(crossings, [](std::uint32_t n) { return n % 2 == 1; }) >= k_enough)
            mask[scene.parts[part]] = 0;
}

std::shared_ptr<const RayTree::Seen> seenOf(const SceneData& scene, const Mask& mask)
{
    {
        const std::lock_guard held(scene.last->lock);
        if (scene.last->seen && scene.last->seen->mask() == mask)
            return scene.last->seen;
    }
    auto                  seen = std::make_shared<const RayTree::Seen>(scene.tree, mask); // others need not wait for it
    const std::lock_guard held(scene.last->lock);
    scene.last->seen = seen;
    return seen;
}

std::map<std::string_view, std::size_t> versionsOf(const SceneData& scene, const Shot& shot)
{
    const auto&                             objects = scene.objects;
    std::map<std::string_view, std::size_t> shown;
    for (std::size_t i = 0; i < objects.size(); ++i)
        shown.try_emplace(objects[i].name, i);
    for (const Shot::Version& v : shot.versions)
        for (std::size_t i = 0; i < objects.size(); ++i)
            if (objects[i].name == v.name && objects[i].version == v.version)
                shown[objects[i].name] = i;
    return shown;
}

Mask drawnMask(const SceneData& scene, const Shot& shot)
{
    auto shown = versionsOf(scene, shot);
    for (const std::string& name : shot.hidden)
        shown.erase(name);
    Mask mask(scene.objects.size(), 0);
    for (const auto& [name, i] : shown)
        mask[i] = 1;
    dropAround(scene, shot.camera.at, mask);
    return mask;
}

std::vector<std::size_t> drawnObjects(const Scene& scene, const Shot& shot)
{
    const auto               mask = drawnMask(scene.data(), shot);
    std::vector<std::size_t> out;
    for (std::size_t i = 0; i < mask.size(); ++i)
        if (mask[i])
            out.push_back(i);
    return out;
}

std::vector<std::string> missingNames(const Scene& scene, const Shot& shot)
{
    std::vector<std::string> out;
    const auto               has = [&](auto is) { return std::ranges::any_of(scene.objects(), is); };
    for (const Shot::Version& v : shot.versions)
        if (!has([&](const Object& o) { return o.name == v.name && o.version == v.version; }))
            out.push_back(v.version.empty() ? v.name : v.name + "@" + v.version);
    for (const auto* names : {&shot.hidden, &shot.light.sources})
        for (const std::string& name : *names)
            if (!has([&](const Object& o) { return o.name == name; }))
                out.push_back(name);
    return out;
}

} // namespace glbsketch
