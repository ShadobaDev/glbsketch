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
    float least  = 0.01f; //!< Two things in each other that come free by a shorter move are not told: they touch.
    float joined = 0.01f; //!< Things no farther apart hold on to each other.
};

/// What was found. Things are told by their places in Scene::objects(). It is what is so, not what is wrong: a lamp may hang.
struct Checked {
    /// Two things in each other.
    struct Through {
        std::size_t first = 0, second = 0;
        /// The shortest move along an axis that takes the first out of the second; the second comes free by the opposite one. Of a post right
        /// through a board it is the way to the board's edge or to the post's end, not the board's thickness.
        Vec3 move;
        Vec3 at; //!< The deepest place found of one of them in the other.
    };
    /// A thing that is joined, through others too, to nothing that reaches as low as the lowest.
    struct Hanging {
        std::size_t                object = 0;
        std::optional<std::size_t> nearest;      //!< Of the things it is not joined to; none when there is no other.
        float                      distance = 0; //!< To it.
    };

    std::vector<Through> through; //!< The longest move first.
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
