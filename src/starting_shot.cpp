/**
 * \file src/starting_shot.cpp
 * \brief Shots to begin from.
 *
 * SPDX-License-Identifier: MIT
 *
 * \author ShadobaDev <shadobadev@gmail.com>
 * \date 2026-12-25
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#include <glbsketch/shot.hpp>

#include "rays.hpp"
#include "scene_data.hpp"
#include "shot_objects.hpp"
#include "vector_math.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace glbsketch {

namespace {

// Somebody standing or sitting: how tall, and how much floor they take, in metres.
constexpr float k_shortestPerson = 1.1f, k_tallestPerson = 1.95f, k_narrowestPerson = 0.25f, k_widestPerson = 1.1f;
constexpr float k_eyesBelowCrown = 0.13f;

/// A thing no thicker than this at the scene's near edge is a wall between the camera and the rest.
constexpr float k_wallThickness = 0.25f;

/// How a subject is looked at.
struct Look {
    float side;     //!< Where the camera stands, as degrees round the subject from its front.
    float away;     //!< How far from a person, in metres; from anything else, from where it ends.
    float height;   //!< Above the floor under the subject.
    float down = 0; //!< Aims this much under a person's eyes, so that more than a head is seen from above.
    float width = 60;
};
constexpr Look k_eyeLevel{24, 2.1f, 1.55f}, k_low{-20, 1.9f, 0.3f}, k_above{30, 2.3f, 2.5f, 0.35f}, k_close{12, 0.95f, 0, 0, 42};
constexpr float k_closeOverEyes = 0.05f; //!< Of the close look, which goes by the eyes and not the floor.

/// Sides tried, as degrees from the look's own, nearest first.
constexpr std::array<float, 11> k_otherSides{0, 25, -25, 50, -50, 75, -75, 100, -100, 130, -130};
constexpr float                 k_freeEnough = 0.85f; //!< Of the way: a side with so much is taken at once,
constexpr float                 k_betterBy   = 0.02f; //!< another only when it has this much more.
constexpr float                 k_body = 0.35f;       //!< The way is looked at from outside the subject,
constexpr float                 k_beforeWall = 0.12f; //!< and ends this much before a wall,
constexpr float                 k_leastAway  = 0.4f;  //!< but not nearer than this.

constexpr float k_wholeWidth = 62;
constexpr float k_wholeHeight = 0.55f; //!< Of the scene's: a little over its middle.
constexpr float k_leastBefore = 0.3f;  //!< Outside the scene, in metres.
constexpr float k_airRound    = 1.05f;

struct Subject {
    Vec3  eyes;       //!< Or the middle of what has none.
    float floor = 0;
    float round = 0;  //!< How far it reaches from its middle, but for a person.
    bool  person = false;
};

/// Takes what it finds out of \p drawn: it does not stand in its own way.
[[nodiscard]] Subject subjectOf(const SceneData& scene, Mask& drawn, const std::string& name)
{
    const auto person = [&](const Object& o) {
        const Vec3 d = o.box.high - o.box.low;
        return d.z >= k_shortestPerson && d.z <= k_tallestPerson && std::min(d.x, d.y) >= k_narrowestPerson && std::max(d.x, d.y) <= k_widestPerson;
    };
    const Object* found = nullptr;
    for (std::size_t i = 0; i < scene.objects.size(); ++i) {
        const Object& o = scene.objects[i];
        if (!drawn[i])
            continue;
        if (name.empty() ? person(o) && (!found || (found->version.empty() && !o.version.empty())) : o.name == name)
            found = &o;
    }
    const Vec3 middle = (scene.box.low + scene.box.high) * 0.5f;
    if (!found) { // what the middle is in, when it is in anything
        Mask outside = drawn;
        dropAround(scene, middle, outside);
        if (const auto differs = std::ranges::mismatch(drawn, outside); differs.in1 != drawn.end())
            found = &scene.objects[static_cast<std::size_t>(differs.in1 - drawn.begin())];
    }
    if (!found)
        return {middle, scene.box.low.z};
    drawn[static_cast<std::size_t>(found - scene.objects.data())] = 0;
    const Box& box = found->box;
    Subject    out{(box.low + box.high) * 0.5f, box.low.z};
    out.person = person(*found);
    if (out.person)
        out.eyes.z = box.high.z - k_eyesBelowCrown;
    else
        out.round = std::hypot(box.high.x - box.low.x, box.high.y - box.low.y) / 2;
    return out;
}

[[nodiscard]] Camera lookingAt(const RayTree::Seen& seen, Subject subject, Look look, Camera camera)
{
    if (subject.person)
        subject.eyes.z -= look.down;
    look.away += subject.round;
    const float height = look.height > 0 ? subject.floor + look.height : subject.eyes.z + k_closeOverEyes;
    float       best   = -std::numeric_limits<float>::infinity();
    for (const float more : k_otherSides) {
        const float side = (look.side + more) * k_degree;
        const Vec3  to{std::sin(side) * look.away, -std::cos(side) * look.away, height - subject.eyes.z};
        const float all = length(to);
        const Vec3  way = to * (1 / all);
        Hit         hit;
        const bool  wall = seen.first(subject.eyes + way * k_body, way, all, hit);
        const float free = wall ? std::min(all, hit.distance + k_body - k_beforeWall) / all : 1;
        if (free > best + k_betterBy) {
            best      = free;
            camera.at = subject.eyes + way * std::max(k_leastAway, free * all);
        }
        if (free > k_freeEnough)
            break;
    }
    camera       = aimed(camera, subject.eyes);
    camera.width = look.width;
    return camera;
}

/// Before the scene's near side, so far that its middle fits the picture.
void takeWhole(const SceneData& scene, float aspect, Shot& shot)
{
    const Box&  box  = scene.box;
    const Vec3  size = box.high - box.low;
    const float reach = std::tan(k_wholeWidth / 2 * k_degree) / std::max(aspect, 1.f); // half the picture's height, a metre away
    const float needed = std::max(size.x / (2 * reach * aspect), size.z / (2 * reach)) * k_airRound;
    shot.camera.at     = {(box.low.x + box.high.x) / 2, box.low.y - std::max(k_leastBefore, needed - size.y / 2), box.low.z + size.z * k_wholeHeight};
    shot.camera.width  = k_wholeWidth;
    shot.camera        = aimed(shot.camera, {shot.camera.at.x, box.high.y, box.low.z + size.z / 2});
    for (const Object& o : scene.objects)
        if (o.box.high.y < box.low.y + k_wallThickness && std::ranges::find(shot.hidden, o.name) == shot.hidden.end())
            shot.hidden.push_back(o.name);
}

} // namespace

Shot startingShot(const Scene& scene, Start start, float aspect, Shot from, const std::string& subject)
{
    const SceneData& data = scene.data();
    from.camera           = {};
    if (start == Start::Whole) {
        takeWhole(data, aspect, from);
        return from;
    }
    from.camera.at.z  = std::numeric_limits<float>::infinity(); // in nothing yet
    Mask       drawn  = drawnMask(data, from);
    const Look look   = start == Start::EyeLevel ? k_eyeLevel : start == Start::Low ? k_low : start == Start::Above ? k_above : k_close;
    const Subject at  = subjectOf(data, drawn, subject);
    from.camera       = lookingAt(RayTree::Seen(data.tree, drawn), at, look, Camera{});
    return from;
}

} // namespace glbsketch
