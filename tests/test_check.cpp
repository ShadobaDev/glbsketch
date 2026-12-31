/**
 * \file tests/test_check.cpp
 * \brief What goes through what, and what hangs in the air.
 *
 * SPDX-License-Identifier: MIT
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#include "glb_builder.hpp"

#include <glbsketch/check.hpp>

#include <gtest/gtest.h>

#include <cmath>
#include <numbers>
#include <numeric>
#include <string>
#include <utility>
#include <vector>

using namespace glbsketch;

namespace {

constexpr float k_near = 1e-3f; //!< Metres.

Checked checked(const GlbBuilder& builder, const CheckOptions& options = {})
{
    const Scene              scene = Scene::read(builder.write());
    std::vector<std::size_t> all(scene.objects().size());
    std::iota(all.begin(), all.end(), std::size_t{0});
    return check(scene, all, options).value();
}

/// Adds a box with no top: it has no inside.
void addOpenBox(GlbBuilder& b, const std::string& name, const std::array<float, 3>& low, const std::array<float, 3>& high)
{
    std::vector<float> points;
    for (int i = 0; i < 8; ++i)
        points.insert(points.end(), {i & 1 ? high[0] : low[0], i & 4 ? high[2] : low[2], -(i & 2 ? high[1] : low[1])});
    const int at = b.points(points), corners = b.indices({0, 2, 3, 0, 3, 1, 0, 1, 5, 0, 5, 4, 2, 6, 7, 2, 7, 3, 0, 4, 6, 0, 6, 2, 1, 3, 7, 1, 7, 5});
    b.node("\"name\":\"" + name + "\",\"mesh\":" + std::to_string(b.mesh(at, ",\"indices\":" + std::to_string(corners))));
}

/// Adds a ball, its corners written anew along the seam as a modeller does.
void addBall(GlbBuilder& b, const std::string& name, const std::array<float, 3>& centre, float radius)
{
    constexpr int              k_round = 24;
    std::vector<float>         points;
    std::vector<std::uint16_t> corners;
    for (int i = 0; i <= k_round; ++i)
        for (int j = 0; j <= k_round; ++j) {
            const float down = static_cast<float>(i) / k_round * std::numbers::pi_v<float>, round = static_cast<float>(j) / k_round * 2 * std::numbers::pi_v<float>;
            points.insert(points.end(), {centre[0] + radius * std::sin(down) * std::cos(round), centre[2] + radius * std::cos(down), -centre[1] - radius * std::sin(down) * std::sin(round)});
        }
    for (int i = 0; i < k_round; ++i)
        for (int j = 0; j < k_round; ++j) {
            const auto at = [&](int u, int v) { return static_cast<std::uint16_t>(u * (k_round + 1) + v); };
            corners.insert(corners.end(), {at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j), at(i + 1, j + 1), at(i, j + 1)});
        }
    const int at = b.points(points), indices = b.indices(corners);
    b.node("\"name\":\"" + name + "\",\"mesh\":" + std::to_string(b.mesh(at, ",\"indices\":" + std::to_string(indices))));
}

} // namespace

TEST(Check, WhatGoesThroughIsToldWithTheShortestWayOut)
{
    GlbBuilder b;
    b.box("board", {-1, -1, 1}, {1, 1, 1.04f});
    b.box("post", {0.5f, 0.1f, 0}, {0.6f, 0.2f, 2}); // right through it, half a metre from its side
    b.box("crate", {-0.5f, -0.5f, 0.7f}, {-0.4f, -0.4f, 1.015f}); // 15 mm into it from below
    const Checked c = checked(b);
    ASSERT_EQ(c.through.size(), 2u);
    EXPECT_EQ(c.through[0].first, 0u); // the longest way first
    EXPECT_EQ(c.through[0].second, 1u);
    EXPECT_NEAR(c.through[0].move.x, -0.5f, k_near); // the board, away from the post
    EXPECT_NEAR(c.through[0].move.y, 0, k_near);
    EXPECT_NEAR(c.through[0].at.z, 1.02f, k_near);
    EXPECT_EQ(c.through[1].second, 2u);
    EXPECT_NEAR(c.through[1].move.z, 0.015f, k_near);
    EXPECT_TRUE(c.unsure.empty());
    EXPECT_TRUE(c.hanging.empty()); // the board and the crate hold on to the post

    EXPECT_EQ(checked(b, {.least = 0.02f}).through.size(), 1u);
}

TEST(Check, TheWayOutIsFoundAlongEveryAxis)
{
    for (const auto& [low, move] : std::vector<std::pair<std::array<float, 3>, Vec3>>{{{1.9f, 0.5f, 0.5f}, {-0.1f, 0, 0}}, {{-0.9f, 0.5f, 0.5f}, {0.1f, 0, 0}}, {{0.5f, 1.9f, 0.5f}, {0, -0.1f, 0}},
                                                                                       {{0.5f, -0.9f, 0.5f}, {0, 0.1f, 0}}, {{0.5f, 0.5f, 1.9f}, {0, 0, -0.1f}}, {{0.5f, 0.5f, -0.9f}, {0, 0, 0.1f}}}) {
        GlbBuilder b;
        b.box("block", {0, 0, 0}, {2, 2, 2});
        b.box("other", low, {low[0] + 1, low[1] + 1, low[2] + 1});
        const Checked c = checked(b);
        ASSERT_EQ(c.through.size(), 1u);
        EXPECT_NEAR(c.through[0].move.x, move.x, k_near);
        EXPECT_NEAR(c.through[0].move.y, move.y, k_near);
        EXPECT_NEAR(c.through[0].move.z, move.z, k_near);
    }
}

TEST(Check, AThingWhollyWithinAnotherIsFound)
{
    GlbBuilder b;
    b.box("block", {0, 0, 0}, {2, 2, 2});
    b.box("pearl", {0.9f, 0.9f, 0.9f}, {1.1f, 1.1f, 1.1f});
    const Checked c = checked(b);
    ASSERT_EQ(c.through.size(), 1u);
    EXPECT_NEAR(std::abs(c.through[0].move.x + c.through[0].move.y + c.through[0].move.z), 1.1f, k_near);
    ASSERT_EQ(c.hanging.size(), 1u); // it touches nothing: neither surface meets the other
    EXPECT_NEAR(c.hanging[0].distance, 0.9f, k_near);
}

TEST(Check, RoundThingsHaveAnInsideThoughTheirSeamIsWrittenTwice)
{
    GlbBuilder b;
    addBall(b, "left", {0, 0, 1}, 1);
    addBall(b, "right", {1.5f, 0, 1}, 1);
    const Checked c = checked(b);
    ASSERT_EQ(c.through.size(), 1u);
    EXPECT_NEAR(std::abs(c.through[0].move.x), 0.5f, 0.02f); // a ball of flat faces
}

TEST(Check, ThingsThatTouchHoldOnAndAreNotInEachOther)
{
    GlbBuilder b;
    b.box("floor", {-5, -5, -0.1f}, {5, 5, 0});
    b.box("beam", {-1, -0.1f, 0}, {1, 0.1f, 0.5f});
    b.box("plank", {-0.1f, -1, 0.5f}, {0.1f, 1, 0.55f}); // across it: no corner of either is on the other
    b.box("cup", {0, 0.8f, 0.555f}, {0.05f, 0.85f, 0.6f}); // 5 mm over it
    const Checked c = checked(b);
    EXPECT_TRUE(c.through.empty());
    EXPECT_TRUE(c.hanging.empty());

    const Checked fine = checked(b, {.joined = 0.001f});
    ASSERT_EQ(fine.hanging.size(), 1u);
    EXPECT_EQ(fine.hanging[0].object, 3u);
}

TEST(Check, AThingOfTwoPiecesHoldsOnByEither)
{
    GlbBuilder b;
    b.box("floor", {-5, -5, -0.1f}, {5, 5, 0});
    const int left = b.node("\"mesh\":" + std::to_string(b.box({0, 0, 0}, {1, 1, 1})), false), right = b.node("\"mesh\":" + std::to_string(b.box({2, 0, 0}, {3, 1, 1})), false);
    b.node("\"name\":\"pair\",\"children\":[" + std::to_string(left) + "," + std::to_string(right) + "]");
    EXPECT_TRUE(checked(b).hanging.empty());

    // Both in one other thing: it is told once, and both have to come out.
    b.box("block", {0.5f, 0.2f, 0.9f}, {2.5f, 0.8f, 1.5f});
    b.box("shelf", {2.9f, 0.2f, 0.4f}, {3.5f, 0.8f, 0.5f});
    const Checked c = checked(b);
    ASSERT_EQ(c.through.size(), 2u);
    EXPECT_NEAR(c.through[0].move.z, -0.1f, k_near);
    EXPECT_NEAR(std::abs(c.through[1].move.x), 0.1f, k_near);
}

TEST(Check, ATipOnTheMiddleOfAFaceHoldsOn)
{
    for (const bool first : {true, false}) {
        GlbBuilder b;
        const auto tip = [&] {
            const int points = b.points({0, 0, 0, 0.1f, 1, 0, 0, 1, 0.1f, -0.1f, 1, -0.1f}), corners = b.indices({0, 1, 2, 0, 2, 3, 0, 3, 1, 1, 3, 2});
            b.node("\"name\":\"tip\",\"mesh\":" + std::to_string(b.mesh(points, ",\"indices\":" + std::to_string(corners))));
        };
        if (first)
            tip();
        b.box("floor", {-5, -5, -0.1f}, {5, 5, 0});
        if (!first)
            tip();
        EXPECT_TRUE(checked(b).hanging.empty());
    }
}

TEST(Check, WhatHangsIsToldWithTheNearestThing)
{
    GlbBuilder b;
    b.box("floor", {-5, -5, -0.1f}, {5, 5, 0});
    b.box("table", {0, 0, 0}, {1, 1, 0.75f});
    b.box("bottle", {0.4f, 0.4f, 0.9f}, {0.5f, 0.5f, 1.1f});
    b.box("cork", {0.44f, 0.44f, 1.1f}, {0.46f, 0.46f, 1.12f}); // on the bottle, and with it in the air
    b.box("far", {4, 4, 3}, {4.5f, 4.5f, 3.5f});
    const Checked c = checked(b);
    ASSERT_EQ(c.hanging.size(), 3u);
    EXPECT_EQ(c.hanging[0].object, 2u);
    EXPECT_EQ(c.hanging[0].nearest, 1u);
    EXPECT_NEAR(c.hanging[0].distance, 0.15f, k_near);
    EXPECT_EQ(c.hanging[1].object, 3u);
    EXPECT_EQ(c.hanging[1].nearest, 1u); // and not the bottle it is joined to
    EXPECT_EQ(c.hanging[2].object, 4u);
    EXPECT_NEAR(c.hanging[2].distance, 3, k_near);
}

TEST(Check, WithNoFloorWhatReachesAsLowStands)
{
    GlbBuilder b;
    b.box("one", {0, 0, 0}, {1, 1, 1});
    b.box("other", {3, 0, 0.005f}, {4, 1, 1});
    b.box("lifted", {6, 0, 0.05f}, {7, 1, 1});
    const Checked c = checked(b);
    ASSERT_EQ(c.hanging.size(), 1u);
    EXPECT_EQ(c.hanging[0].object, 2u);
}

TEST(Check, VersionsOfOneThingAreNotHeldAgainstEachOther)
{
    GlbBuilder b;
    b.box("door@shut", {0, 0, 0}, {1, 0.1f, 2});
    b.box("door@open", {0, 0, 0.5f}, {0.1f, 1, 2});
    const Checked c = checked(b);
    EXPECT_TRUE(c.through.empty());
    ASSERT_EQ(c.hanging.size(), 1u);
    EXPECT_FALSE(c.hanging[0].nearest.has_value());
}

TEST(Check, OnlyWhatIsAskedAboutIsThere)
{
    GlbBuilder b;
    b.box("block", {0, 0, 0}, {1, 1, 1});
    b.box("crate", {0.5f, 0.5f, 0.5f}, {2, 2, 2});
    b.box("other", {0.5f, 0.5f, 0}, {2, 2, 2});
    const Scene                      scene = Scene::read(b.write());
    const std::array<std::size_t, 3> two{2, 0, 2}; // in any order, and twice is once
    const Checked                    c = check(scene, two).value();
    ASSERT_EQ(c.through.size(), 1u);
    EXPECT_EQ(c.through[0].first, 0u);
    EXPECT_EQ(c.through[0].second, 2u);
    EXPECT_TRUE(check(scene, {}).value().hanging.empty());
}

TEST(Check, AThingWithAHoleCanBeInAnotherButHasNoInside)
{
    GlbBuilder closed;
    closed.box("block", {0, 0, 0}, {1, 1, 1});
    addOpenBox(closed, "bin", {0.5f, 0.3f, 0.3f}, {1.5f, 0.6f, 0.6f});
    ASSERT_EQ(checked(closed).through.size(), 1u);
    EXPECT_NEAR(checked(closed).through[0].move.x, -0.5f, k_near);

    GlbBuilder open;
    addOpenBox(open, "tub", {0, 0, 0}, {1, 1, 1});
    addOpenBox(open, "bin", {0.5f, 0.3f, 0.3f}, {1.5f, 0.6f, 0.6f});
    const Checked c = checked(open);
    EXPECT_TRUE(c.through.empty());
    ASSERT_EQ(c.unsure.size(), 1u);
    EXPECT_EQ(c.unsure[0].first, 0u);
    EXPECT_EQ(c.unsure[0].second, 1u);
}

TEST(Check, ItStopsWhenAsked)
{
    std::stop_source stop;
    stop.request_stop();
    GlbBuilder near, apart;
    near.box("one", {0, 0, 0}, {1, 1, 1});
    near.box("other", {0.5f, 0, 0}, {2, 1, 1});
    apart.box("one", {0, 0, 0}, {1, 1, 1});
    apart.box("other", {0, 0, 5}, {1, 1, 6});
    const std::array<std::size_t, 2> all{0, 1};
    EXPECT_FALSE(check(Scene::read(near.write()), all, {}, stop.get_token()).has_value());
    EXPECT_FALSE(check(Scene::read(apart.write()), all, {}, stop.get_token()).has_value());
}

TEST(Check, WhatCannotBeAskedIsRefused)
{
    GlbBuilder b;
    b.box("one", {0, 0, 0}, {1, 1, 1});
    const Scene                      scene = Scene::read(b.write());
    const std::array<std::size_t, 1> none{1}, one{0};
    EXPECT_THROW(static_cast<void>(check(scene, none)), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(check(scene, one, {.least = 0})), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(check(scene, one, {.joined = -1})), std::invalid_argument);
}
