/**
 * \file src/ray_tree.hpp
 * \brief Finds what a ray meets first.
 *
 * SPDX-License-Identifier: MIT
 *
 * \author ShadobaDev <shadobadev@gmail.com>
 * \date 2026-12-25
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#ifndef GLBSKETCH_RAY_TREE_HPP
#define GLBSKETCH_RAY_TREE_HPP

#include "triangle.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace glbsketch {

/// Where a ray met a triangle.
struct Hit {
    float         distance = 0;
    float         u = 0, v = 0;   //!< How much of the triangle's second and third corner the place is.
    std::uint32_t triangle = 0;   //!< In SceneData::triangles.
};

/// A ray looks no farther than this, in metres.
inline constexpr float k_farAway = 1e9f;

/// Threads for long work: all the computer has but for two, which are for the program's window and all else.
[[nodiscard]] unsigned spareThreads() noexcept;

/// The number of no object.
inline constexpr std::uint32_t k_noObject = 0xFFFFFFFF;

/// Which objects a ray sees: a byte for each, not zero for yes.
using Mask = std::vector<std::uint8_t>;

/**
 * \class RayTree
 * \brief A scene's triangles in boxes within boxes, so that a ray is tried against a few of them.
 *
 * Built once for the whole scene. A picture shows a part of it: Seen has the same boxes drawn in to what is seen.
 */
class RayTree {
public:
    class Seen;

    RayTree() = default; //!< To be given a tree: it cannot be asked.
    /// Of at least one. \p threads build it, the same one however many; 0: as many as spareThreads() says.
    explicit RayTree(std::span<const Triangle> triangles, unsigned threads = 0);

    /// Adds to \p out the triangles in the boxes a ray from \p from along \p way goes through: all it crosses, and some it does not.
    void passing(Vec3 from, Vec3 way, std::vector<std::uint32_t>& out) const;

    [[nodiscard]] std::size_t depth() const noexcept { return m_depth; } //!< The most boxes within one another.

private:
    /// A triangle as a ray is tried against it.
    struct Leaf {
        Vec3          corner, toSecond, toThird;
        std::uint32_t triangle, object;
    };
    /// count 0: two boxes at first and first + 1; else leaves from first on. A box stands before those within it.
    struct Node {
        Box           box;
        std::uint32_t first = 0, count = 0;
    };

    static void cover(Box& box, const Leaf& leaf) noexcept;
    /// Parts the leaves from \p begin to \p end among boxes in \p node of \p nodes, which grow by them. \return The most boxes within one another.
    std::size_t split(std::vector<Node>& nodes, std::size_t node, std::size_t begin, std::size_t end, std::size_t depth, unsigned threads);

    std::vector<Node> m_nodes;
    std::vector<Leaf> m_leaves;
    std::size_t       m_depth = 0;
};

/**
 * \class RayTree::Seen
 * \brief The objects of a tree a ray sees. It costs a look at every triangle to make, much less than a tree of its own.
 */
class RayTree::Seen {
public:
    /// \p tree outlives this.
    Seen(const RayTree& tree, Mask mask);

    /// The first triangle met from \p from along \p way (one long), nearer than \p far. \return Whether there is one.
    [[nodiscard]] bool first(Vec3 from, Vec3 way, float far, Hit& hit) const noexcept;
    [[nodiscard]] const Mask& mask() const noexcept { return m_mask; }
    /// Whether anything stands in the way, but for the object \p except.
    [[nodiscard]] bool blocked(Vec3 from, Vec3 way, float far, std::uint32_t except = k_noObject) const noexcept;

private:
    [[nodiscard]] static bool meets(const Leaf& leaf, Vec3 from, Vec3 way, float far, Hit& hit) noexcept;
    template <class Meet>
    void walk(Vec3 from, Vec3 way, float& far, const Meet& meet) const noexcept;

    const std::vector<Leaf>& m_leaves;
    std::vector<Node>        m_nodes;
    Mask                     m_mask;
};

} // namespace glbsketch

#endif // GLBSKETCH_RAY_TREE_HPP
