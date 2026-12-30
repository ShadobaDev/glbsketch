/**
 * \file tests/test_line_finder.cpp
 * \brief Which lines a picture gets, and which of two that would run together.
 *
 * SPDX-License-Identifier: MIT
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#include "line_finder.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <functional>
#include <vector>

using namespace glbsketch;

namespace {

constexpr int   k_side   = 80;    //!< Rays across the picture and down it.
constexpr int   k_middle = 40;
constexpr float k_apart  = 0.005f; //!< Metres from one ray to the next, on a wall 2 m away.

/// A flat wall seen from the front: \p depth metres away, a piece of its own.
Point wall(int x, int y, std::uint32_t part, float depth, Vec3 normal = {0, -1, 0})
{
    Point p;
    p.met      = true;
    p.flat     = true;
    p.part     = part;
    p.distance = depth;
    p.normal   = normal;
    p.at       = {static_cast<float>(x) * k_apart, depth, -static_cast<float>(y) * k_apart};
    return p;
}

/// The lines of the picture that has \p met at each place, for lines 2 rays wide: what is between two and 4 rays wide is a sliver.
std::vector<std::vector<int>> lines(const std::function<Point(int, int)>& met)
{
    std::vector<Point> points;
    for (int y = 0; y < k_side; ++y)
        for (int x = 0; x < k_side; ++x)
            points.push_back(met(x, y));
    LineFinder finder(k_side, k_side, 2, 1, k_apart / 2);
    finder.start(points, 0, k_side);
    for (const auto step : {&LineFinder::compare, &LineFinder::findStrays, &LineFinder::mend, &LineFinder::joinSlivers})
        for (int y = 0; y < k_side; ++y)
            (finder.*step)(y);
    std::vector<std::vector<int>> out;
    for (int y = 0; y < k_side; ++y) {
        std::vector<std::uint8_t> row(k_side);
        finder.ink(y, row.data(), {}, nullptr);
        out.emplace_back();
        for (int x = 0; x < k_side; ++x)
            if (row[static_cast<std::size_t>(x)] > 0)
                out.back().push_back(x);
    }
    return out;
}

using Row = std::vector<int>;

} // namespace

TEST(LineFinder, ARayThatMetTheEndOfAnotherSurfaceIsNoSpeck)
{
    const auto with = [](float depth) {
        return lines([depth](int x, int y) { return x == k_middle && y == k_middle ? wall(x, y, 2, depth, {0, 0, 1}) : wall(x, y, 1, 2); });
    };
    EXPECT_EQ(with(2)[k_middle], Row{});
    EXPECT_EQ(with(1.9f)[k_middle], (Row{k_middle - 1, k_middle})) << "a thing before the wall, however small";
}

TEST(LineFinder, OfTwoLinesSideBySideTheOneThatMattersStays)
{
    // A board on a wall: its narrow side, turned away, then its front.
    const auto board = [](int side) {
        return lines([side](int x, int y) {
            return x < k_middle ? wall(x, y, 1, 2) : x < k_middle + side ? wall(x, y, 2, 1.995f, {-1, 0, 0}) : wall(x, y, 2, 1.99f);
        });
    };
    EXPECT_EQ(board(4)[k_middle], Row{k_middle - 1}) << "where it leaves the wall; its edge is gone";
    EXPECT_EQ(board(7)[k_middle], (Row{k_middle - 1, k_middle - 1 + 7}));
}

TEST(LineFinder, AnOutlineStaysHoweverNearAnotherIs)
{
    // The far wall between two things that stand before it, and a rod before the wall.
    const Row two{k_middle - 1, k_middle + 2};
    EXPECT_EQ(lines([](int x, int y) { return x < k_middle ? wall(x, y, 1, 1) : x < k_middle + 3 ? wall(x, y, 2, 3) : wall(x, y, 3, 1.5f); })[k_middle], two);
    EXPECT_EQ(lines([](int x, int y) { return x < k_middle || x > k_middle + 2 ? wall(x, y, 1, 3) : wall(x, y, 2, 1); })[k_middle], two);
    EXPECT_EQ(lines([](int x, int y) { return x < k_middle ? wall(x, y, 1, 1) : x < k_middle + 3 ? wall(x, y, 2, 3) : wall(x, y, 2, 3, {1, 0, 0}); })[k_middle], two)
        << "an edge of the far one, near the outline by chance";
    EXPECT_EQ(lines([](int x, int y) { return x < k_middle ? wall(x, y, 1, 1.8f) : x < k_middle + 3 ? wall(x, y, 2, 2) : wall(x, y, 3, 5); })[k_middle], two)
        << "a thing before a thing before the far wall";
}

TEST(LineFinder, ASliverEndsWhereAnotherThingStandsBeforeIt)
{
    // A sill's top between the window and its front, and somebody's arm before the front.
    constexpr int k_arm = k_middle + 5, k_past = k_arm + 6;
    const auto    met   = [](int x, int y) {
        if (y >= k_arm && y < k_past && x >= k_middle + 2)
            return wall(x, y, 9, 1);
        return x < k_middle ? wall(x, y, 1, 2) : x < k_middle + 4 ? wall(x, y, 2, 1.99f, {-1, 0, 0}) : wall(x, y, 2, 1.98f);
    };
    const auto drawn = lines(met);
    EXPECT_EQ(drawn[k_middle].size(), 1u);
    for (int y = k_arm; y < k_past; ++y)
        EXPECT_TRUE(std::ranges::count(drawn[static_cast<std::size_t>(y)], k_middle + 1)) << "the arm's outline, row " << y;
}

TEST(LineFinder, ASurfaceSeenAlongItselfIsNoStepButInItsOwnPiece)
{
    // A shelf's top, a ray to each quarter of a metre of it, before the wall behind and up to its front.
    const auto shelf = [](std::uint32_t front) {
        return lines([front](int x, int y) {
            if (x < k_middle || x >= k_middle + 4)
                return x < k_middle ? wall(x, y, 1, 6) : wall(x, y, front, 2);
            Point p = wall(x, y, 2, 3 - static_cast<float>(x - k_middle) * .25f, {-1, 0, 0});
            p.at.x  = (k_middle + 4) * k_apart;
            return p;
        })[k_middle];
    };
    EXPECT_EQ(shelf(2), Row{k_middle - 1});
    EXPECT_EQ(shelf(3), (Row{k_middle - 1, k_middle + 3})) << "another thing, whose edge is at that height by chance";
}

TEST(LineFinder, ASliverThatGrowsIsLeftWithoutATick)
{
    const auto drawn = lines([](int x, int y) {
        return x < k_middle ? wall(x, y, 1, 2) : x < k_middle + (y < k_middle ? 4 : 7) ? wall(x, y, 2, 1.99f, {-1, 0, 0}) : wall(x, y, 2, 1.98f);
    });
    EXPECT_EQ(drawn[k_middle - 1], (Row{k_middle - 1, k_middle + 4, k_middle + 5, k_middle + 6})) << "where it is wider below, and no more";
    EXPECT_EQ(drawn[k_middle], (Row{k_middle - 1, k_middle + 6}));
}

TEST(LineFinder, ALineOfTheSurfaceBeyondGoesOnThroughASliver)
{
    const auto drawn = lines([](int x, int y) {
        const Vec3 front = y < k_middle ? Vec3{0, 0, 1} : Vec3{0, -1, 0};
        return x < k_middle ? wall(x, y, 1, 2) : x < k_middle + 4 ? wall(x, y, 2, 1.99f, {-1, 0, 0}) : wall(x, y, 2, 1.98f, front);
    });
    EXPECT_EQ(drawn[k_middle - 1].size(), static_cast<std::size_t>(k_side - k_middle + 1)) << "from the wall on";
}

TEST(LineFinder, AHairlineSliverGoesHoweverShort)
{
    const auto drawn = lines([](int x, int y) {
        const bool side = x < k_middle + 2 && y > k_middle - 5 && y < k_middle + 5;
        return x < k_middle ? wall(x, y, 1, 2) : side ? wall(x, y, 2, 1.99f, {-1, 0, 0}) : wall(x, y, 2, 1.99f);
    });
    for (const Row& row : drawn)
        EXPECT_EQ(row, Row{k_middle - 1});
}

TEST(LineFinder, LinesMeetInACorner)
{
    // Three faces of a box, the middle one a wedge that opens downwards.
    const auto drawn = lines([](int x, int y) {
        const int wide = y - k_middle;
        return x < k_middle - wide ? wall(x, y, 1, 2, {-1, 0, 0}) : x > k_middle + wide ? wall(x, y, 1, 2, {1, 0, 0}) : wall(x, y, 1, 2);
    });
    for (int wide = 0; wide < 20; ++wide)
        EXPECT_EQ(drawn[static_cast<std::size_t>(k_middle + wide)], (Row{k_middle - wide - 1, k_middle + wide, k_middle + wide + 1}));
}

TEST(LineFinder, ManyLinesSideBySideAllStay)
{
    const auto drawn = lines([](int x, int y) {
        constexpr Vec3 k_ways[] = {{0, -1, 0}, {1, 0, 0}, {-1, 0, 0}};
        return wall(x, y, static_cast<std::uint32_t>(x / 3), 2, k_ways[x / 3 % 3]);
    });
    // The first goes on past the picture, so it may be wide, and takes the second in.
    for (int x = 8; x < k_side - 1; x += 3)
        EXPECT_TRUE(std::ranges::count(drawn[k_middle], x)) << x;
}
