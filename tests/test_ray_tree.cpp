/**
 * \file tests/test_ray_tree.cpp
 * \brief What a ray meets, against trying every triangle.
 *
 * SPDX-License-Identifier: MIT
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#include "ray_tree.hpp"
#include "vector_math.hpp"

#include <gtest/gtest.h>

#include <random>
#include <vector>

using namespace glbsketch;

namespace {

constexpr float k_near = 1e-3f; //!< Metres.

std::vector<Triangle> scattered(std::size_t count, std::uint32_t objects)
{
    std::mt19937                          random(7);
    std::uniform_real_distribution<float> place(-5, 5), side(-1, 1);
    std::vector<Triangle>                 out(count);
    for (std::size_t i = 0; i < count; ++i) {
        const Vec3 at{place(random), place(random), place(random)};
        out[i].corners = {at, at + Vec3{side(random), side(random), side(random)}, at + Vec3{side(random), side(random), side(random)}};
        out[i].object  = static_cast<std::uint32_t>(i) % objects;
    }
    return out;
}

} // namespace

TEST(RayTree, ARayMeetsWhatTryingEveryTriangleFinds)
{
    constexpr std::uint32_t k_objects = 5;
    const auto              triangles = scattered(2000, k_objects);
    const RayTree           tree(triangles);
    const Mask              mask{1, 0, 1, 0, 1};
    const RayTree::Seen     seen(tree, mask);
    std::vector<RayTree>    alone; // each triangle in a tree of its own, which has nothing to choose from
    for (const Triangle& t : triangles)
        alone.emplace_back(std::span(&t, 1));

    std::mt19937                          random(11);
    std::uniform_real_distribution<float> way(-1, 1);
    int                                   met = 0;
    for (int i = 0; i < 300; ++i) {
        const Vec3 from{way(random), way(random), way(random)}, to = unit({way(random), way(random), way(random)});
        Hit        nearest;
        bool       any = false;
        for (std::size_t t = 0; t < triangles.size(); ++t) {
            Hit hit;
            if (mask[triangles[t].object] && RayTree::Seen(alone[t], mask).first(from, to, any ? nearest.distance : k_farAway, hit)) {
                nearest = hit;
                any     = true;
            }
        }
        Hit hit;
        ASSERT_EQ(seen.first(from, to, k_farAway, hit), any);
        ASSERT_EQ(seen.blocked(from, to, k_farAway), any);
        if (any) {
            EXPECT_NEAR(hit.distance, nearest.distance, k_near);
            EXPECT_FALSE(seen.blocked(from, to, nearest.distance - k_near));
            ++met;
        }
    }
    EXPECT_GT(met, 100);
}

TEST(RayTree, ItIsTheSameHoweverManyThreadsBuildIt)
{
    const auto    triangles = scattered(40'000, 1); // enough for several to have a part of
    const RayTree one(triangles, 1), many(triangles, 7);
    EXPECT_EQ(one.depth(), many.depth());
    const RayTree::Seen                   a(one, {1}), b(many, {1});
    std::mt19937                          random(13);
    std::uniform_real_distribution<float> way(-1, 1);
    for (int i = 0; i < 1000; ++i) {
        const Vec3 from{way(random), way(random), way(random)}, to = unit({way(random), way(random), way(random)});
        Hit        first, second;
        ASSERT_EQ(a.first(from, to, k_farAway, first), b.first(from, to, k_farAway, second));
        ASSERT_EQ(first.triangle, second.triangle);
    }
}

TEST(RayTree, ASceneMadeToNestDeepDoesNot)
{
    // Each twice as far as the one before: cut where they lie best, they would part one at a time.
    std::vector<Triangle> triangles;
    for (int axis = 0; axis < 3; ++axis)
        for (int i = 0; i < 250; ++i) {
            const float at = std::ldexp(1.f, i / 2 - 60) * (i % 2 ? 1.f : 1.5f);
            Triangle    t;
            const Vec3  corner = axis == 0 ? Vec3{at, 0, 0} : axis == 1 ? Vec3{0, at, 0} : Vec3{0, 0, at};
            t.corners          = {corner, corner + Vec3{0, 1e-3f, 0}, corner + Vec3{0, 0, 1e-3f}};
            triangles.push_back(t);
        }
    const RayTree tree(triangles);
    EXPECT_LE(tree.depth(), 60u);
    Hit hit;
    EXPECT_TRUE(RayTree::Seen(tree, {1}).first({-1, 1e-4f, 1e-4f}, {1, 0, 0}, k_farAway, hit));
}

TEST(RayTree, ARayInATrianglesPlanePassesIt)
{
    Triangle t;
    t.corners = {Vec3{1, 1, -1}, Vec3{3, 3, -1}, Vec3{2, 2, 1}}; // aslant, so that the ray goes through its box
    const RayTree tree(std::span(&t, 1));
    EXPECT_FALSE(RayTree::Seen(tree, {1}).blocked({0, 0, 0}, unit({1, 1, 0}), k_farAway));
    EXPECT_TRUE(RayTree::Seen(tree, {1}).blocked({2, 0, 0}, {0, 1, 0}, k_farAway));
}

TEST(RayTree, NothingIsMetWhereNothingIsSeen)
{
    const auto    triangles = scattered(100, 1);
    const RayTree tree(triangles);
    EXPECT_FALSE(RayTree::Seen(tree, {0}).blocked({-20, 0, 0}, {1, 0, 0}, k_farAway));
}
