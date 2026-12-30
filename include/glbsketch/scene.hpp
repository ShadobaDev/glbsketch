/**
 * \file include/glbsketch/scene.hpp
 * \brief A 3D scene read from a GLB file: its objects, their versions and sizes.
 *
 * SPDX-License-Identifier: MIT
 *
 * \author ShadobaDev <shadobadev@gmail.com>
 * \date 2026-12-25
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#ifndef GLBSKETCH_SCENE_HPP
#define GLBSKETCH_SCENE_HPP

#include <cstddef>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

/**
 * \namespace glbsketch
 * \brief Draws a 3D scene from a camera as a sketch: lines, shadow and a perspective grid.
 *
 * Lengths are in metres. **Z is up**; x and y lie along the floor. A GLB has y up: its (x, y, z) is (x, -z, y) here.
 */
namespace glbsketch {

/// A point or a direction.
struct Vec3 {
    float x = 0, y = 0, z = 0;
};

/// The room something takes: its lowest and highest corner.
struct Box {
    Vec3 low, high;
};

/**
 * \brief One thing of a scene: a table, a wall, a person.
 *
 * Objects of one name are versions of one thing (a door shut, a door open), of which a picture shows one at a time. In
 * the file a version is written after an `@`: `door@open`.
 */
struct Object {
    std::string name;    //!< UTF-8, as the file has it. No two objects have both the same name and the same version.
    std::string version; //!< Empty when the name says none.
    Box         box;
    std::size_t node = 0; //!< The node of the file it was read from: its place in the list `nodes`.
    /// What the node's maker keeps on it (`extras`): the JSON as the file has it, for the program to read. Empty when there is none.
    std::string extras;
};

/// What a file may hold at most. It is somebody else's: past these it is refused before it can fill the memory.
struct Limits {
    std::size_t bytes     = std::size_t{256} << 20; //!< Of the file.
    std::size_t triangles = 2'000'000;              //!< In the scene, a mesh used twice counted twice.
    std::size_t parts     = 100'000;                //!< Meshes' pieces, counted the same way.
    std::size_t memory    = std::size_t{512} << 20; //!< In bytes, for the file's description while it is read: a short text can ask for much.
};

/// Why a file was not read. what() says it in a sentence, for the person who chose the file.
class SceneError : public std::runtime_error {
public:
    enum class Reason {
        NotGlb,      //!< It is no GLB 2.0 file at all.
        Damaged,     //!< It is one, and contradicts itself or ends too early.
        Unsupported, //!< It needs something that is not read here: compressed geometry, data in another file.
        TooLarge,    //!< It is past the Limits.
        Empty,       //!< There is nothing in it to draw.
    };

    SceneError(Reason reason, const std::string& what) : std::runtime_error(what), m_reason(reason) {}

    [[nodiscard]] Reason reason() const noexcept { return m_reason; }

private:
    Reason m_reason;
};

struct SceneData;

/**
 * \class Scene
 * \brief A scene, read once and never changed.
 *
 * A copy shares what was read, so it is cheap to hand to another thread. Every const function may be called from
 * several threads at once.
 */
class Scene {
public:
    /**
     * \brief Reads a GLB 2.0 file held in memory.
     *
     * Read are the triangles of the file's scene, where its nodes put them, and their normals. Not read: materials,
     * textures, cameras, lights, animations, morph targets and skins (a mesh with a skin stands as it was modelled).
     *
     * An object is a node at the top of the scene, with all that hangs on it. Is there only one, holding the rest
     * and nothing of its own (as many exporters write a scene), the nodes in it are the objects. One with nothing to
     * draw, a camera say, is left out. An unnamed one is `object 3`, by its place; of two of one name with no version
     * between them the later is `chair (2)`.
     *
     * \param glb    The file's bytes; not needed once it returns.
     * \param limits What it may hold at most.
     * \throws SceneError when it is not read. Nothing outside \p glb is ever opened.
     * \throws std::bad_alloc when the computer has no memory left for a scene within the limits.
     */
    [[nodiscard]] static Scene read(std::span<const std::byte> glb, const Limits& limits = {});

    [[nodiscard]] const std::vector<Object>& objects() const noexcept; //!< In the file's order; at least one.
    [[nodiscard]] std::size_t triangleCount() const noexcept;          //!< Of all of them; at least one.
    [[nodiscard]] Box box() const noexcept;                            //!< Round them all.

    /// For the library itself: what a program needs of it, the functions of shot.hpp and drawing.hpp say.
    [[nodiscard]] const SceneData& data() const noexcept { return *m_data; }

private:
    explicit Scene(std::shared_ptr<const SceneData> data) noexcept;

    std::shared_ptr<const SceneData> m_data;
};

/**
 * \brief The GLB file \p glb with \p extras on one of its nodes, in place of what was there.
 *
 * Only that is changed: all else the file has, known here or not, stays as it is, byte for byte. What is to be kept of the old
 * extras (\see Object::extras) is the program's to put into the new ones, and to write the file.
 *
 * \param node   \see Object::node
 * \param extras A JSON value, as a rule an object; that it is right within its brackets the program answers for. Empty: none.
 * \param limits Only the size of the file, which is not to be past it after the change either.
 * \throws SceneError when \p glb is no GLB, is damaged on the way to the node, or would be too large.
 * \throws std::invalid_argument when there is no such node, or \p extras is not one whole value.
 */
[[nodiscard]] std::vector<std::byte> withExtras(std::span<const std::byte> glb, std::size_t node, std::string_view extras, const Limits& limits = {});

} // namespace glbsketch

#endif // GLBSKETCH_SCENE_HPP
