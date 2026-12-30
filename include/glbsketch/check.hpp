/**
 * \file include/glbsketch/check.hpp
 * \brief Tells which things of a scene go through each other, and which hang in the air.
 *
 * SPDX-License-Identifier: MIT
 *
 * \author ShadobaDev <shadobadev@gmail.com>
 * \date 2026-12-30
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#ifndef GLBSKETCH_CHECK_HPP
#define GLBSKETCH_CHECK_HPP

#include <glbsketch/scene.hpp>

#include <cstddef>
#include <optional>
#include <span>
#include <stop_token>
#include <utility>
#include <vector>

namespace glbsketch {

/// How finely a scene is checked, in metres.
struct CheckOptions {
    float deeper = 0.01f; //!< Things less deep in each other are not told: they touch.
    float joined = 0.01f; //!< Things no farther apart hold on to each other.
};

/// What was found. Things are told by their places in Scene::objects(). It is what is so, not what is wrong: a lamp may hang.
struct Checked {
    /// Two things in each other.
    struct Through {
        std::size_t first = 0, second = 0;
        /// How far under the other's surface one of them goes, at the deepest place found; it is looked for along the sides of their
        /// triangles, so they are at least so deep. A post right through a board is half the board deep in it.
        float depth = 0;
        Vec3  at; //!< That place.
    };
    /// A thing that is joined, through others too, to nothing that reaches as low as the lowest.
    struct Hanging {
        std::size_t                object = 0;
        std::optional<std::size_t> nearest;      //!< Of the things it is not joined to; none when there is no other.
        float                      distance = 0; //!< To it.
    };

    std::vector<Through> through; //!< The deepest first.
    std::vector<Hanging> hanging; //!< In the scene's order.
    /// Things whose surfaces meet and both have holes, so that neither has an inside to be in: how deep they are is not known.
    std::vector<std::pair<std::size_t, std::size_t>> unsure;
};

/**
 * \brief Checks \p objects of \p scene against one another.
 *
 * Versions of one thing are not checked against each other, but a version checked is held to be there: give those that are seen
 * together. \see drawnObjects
 *
 * \param objects Places in Scene::objects().
 * \param stop    Asked to stop, it gives up soon.
 * \return Nothing when it was stopped.
 * \throws std::invalid_argument when there is no such object, or an option is not above zero.
 */
[[nodiscard]] std::optional<Checked> check(const Scene& scene, std::span<const std::size_t> objects, const CheckOptions& options = {}, std::stop_token stop = {});

} // namespace glbsketch

#endif // GLBSKETCH_CHECK_HPP
