/**
 * \file include/glbsketch/shot.hpp
 * \brief A shot: a camera, the light, and what of the scene is shown.
 *
 * SPDX-License-Identifier: MIT
 *
 * \author ShadobaDev <shadobadev@gmail.com>
 * \date 2026-12-25
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#ifndef GLBSKETCH_SHOT_HPP
#define GLBSKETCH_SHOT_HPP

#include <glbsketch/camera.hpp>
#include <glbsketch/scene.hpp>

#include <string>
#include <vector>

namespace glbsketch {

/**
 * \brief What throws the shadow: the more of the lights miss a place, the darker it is.
 *
 * With one light, what it misses is in full shadow. With two, what one of them misses is a quarter as dark: the share of them, squared.
 */
struct Light {
    bool  sun       = true;
    float sunYaw    = -15; //!< Where the sun stands, in degrees as Camera::yaw,
    float sunHeight = 38;  //!< and how high above level.
    /// The things that shine, by name, each from the middle of its box. One does not stand in its own light and is lit by it.
    /// One that is hidden shines all the same: left out here, it does not.
    std::vector<std::string> sources = {};
};

/**
 * \brief All that decides a picture of a scene, but for its size.
 *
 * Objects are named here, never numbered: a scene exported again, its objects in another order, is still shown right.
 */
struct Shot {
    /// Which version of a thing is shown; of one not said, the scene's first.
    struct Version {
        std::string name, version;
    };

    Camera                   camera;
    Light                    light;
    std::vector<Version>     versions;
    std::vector<std::string> hidden; //!< Things left out, whichever their version.
};

/**
 * \brief The objects a shot draws, by their places in Scene::objects().
 *
 * Of each thing one version, unless it is hidden or the camera stands in it: inside its material, as in a table top or a wall.
 * Standing in a room is not standing in its walls.
 */
[[nodiscard]] std::vector<std::size_t> drawnObjects(const Scene& scene, const Shot& shot);

/// The things and versions \p shot names, those that shine too, that \p scene does not have, as `door@ajar`. They are passed over.
[[nodiscard]] std::vector<std::string> missingNames(const Scene& scene, const Shot& shot);

/// Where to begin from.
enum class Start {
    Whole,    //!< All of it, from outside: the wall in front is hidden.
    EyeLevel, //!< The subject, as somebody standing by sees it.
    Low,      //!< From near the floor, looking up.
    Above,    //!< From over a head, looking down.
    Close,    //!< The subject's face.
};

/**
 * \brief A shot to begin from: \p from with its camera set to \p start.
 *
 * The subject is the object \p subject; not said, the first one drawn that is the size of a person, one with versions
 * before others; with none, what is in the middle of the scene. The camera is put on a side it is seen from, before a wall and not in it.
 *
 * \param aspect The picture's width by its height.
 */
[[nodiscard]] Shot startingShot(const Scene& scene, Start start, float aspect, Shot from = {}, const std::string& subject = {});

} // namespace glbsketch

#endif // GLBSKETCH_SHOT_HPP
