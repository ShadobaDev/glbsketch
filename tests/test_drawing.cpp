/**
 * \file tests/test_drawing.cpp
 * \brief Shots and their pictures: cameras, lenses, what is shown, lines, shadow, grid.
 *
 * SPDX-License-Identifier: MIT
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#include "glb_builder.hpp"
#include "inside.hpp"

#include <glbsketch/drawing.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <optional>
#include <stop_token>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

using namespace glbsketch;

namespace {

constexpr float k_near = 1e-3f; //!< Metres, or a share of the picture.

/// A room of four walls with a floor, a table in it, a door with two versions and somebody standing.
Scene room()
{
    GlbBuilder b;
    b.box("floor", {-3, -3, -.1f}, {3, 3, 0});
    b.box("front wall", {-3, -3.1f, 0}, {3, -3, 2.5f});
    b.box("back wall", {-3, 3, 0}, {3, 3.1f, 2.5f});
    b.box("left wall", {-3.1f, -3, 0}, {-3, 3, 2.5f});
    b.box("right wall", {3, -3, 0}, {3.1f, 3, 2.5f});
    b.box("table", {-.5f, -.5f, .7f}, {.5f, .5f, .8f});
    b.box("door@shut", {1, 2.9f, 0}, {2, 3, 2});
    b.box("door@open", {1, 2, 0}, {1.1f, 3, 2});
    b.box("Mara@stands", {-2, 1, 0}, {-1.5f, 1.4f, 1.7f});
    b.box("Mara@waves", {-2, 1, 0}, {-1.5f, 1.4f, 1.9f});
    return Scene::read(b.write());
}

Scene oneBox()
{
    GlbBuilder b;
    b.box("box", {-1, 4, -1}, {1, 6, 1});
    return Scene::read(b.write());
}

std::vector<std::string> drawn(const Scene& s, const Shot& shot)
{
    std::vector<std::string> out;
    for (const std::size_t i : drawnObjects(s, shot))
        out.push_back(s.objects()[i].name + (s.objects()[i].version.empty() ? "" : "@" + s.objects()[i].version));
    return out;
}

template <class T>
bool has(const std::vector<T>& in, const std::type_identity_t<T>& what)
{
    return std::ranges::find(in, what) != in.end();
}

/// Where something is in a row or a column of a picture: the pixels with any of it.
std::vector<int> marksInRow(const std::vector<std::uint8_t>& part, int width, int y)
{
    std::vector<int> out;
    for (int x = 0; x < width; ++x)
        if (part[static_cast<std::size_t>(y * width + x)] > 0)
            out.push_back(x);
    return out;
}

DrawOptions small(int width, int height)
{
    DrawOptions o;
    o.width    = width;
    o.height   = height;
    o.fineness = 1;
    o.line     = 1;
    o.threads  = 1; // more only get in each other's way when coverage counts every step
    return o;
}

void expectNear(Vec3 a, Vec3 b)
{
    EXPECT_NEAR(a.x, b.x, k_near);
    EXPECT_NEAR(a.y, b.y, k_near);
    EXPECT_NEAR(a.z, b.z, k_near);
}

} // namespace

TEST(Camera, ItWalksAlongTheFloorAndTurnsOnTheSpot)
{
    Camera c;
    c.yaw   = 90;
    c.pitch = -40;
    expectNear(walked(c, 2, 0, 0).at, {2, 0, 0});
    expectNear(walked(c, 0, 1, 3).at, {0, -1, 3});
    const Camera round = turned(c, 100, 200);
    EXPECT_NEAR(round.yaw, -170, k_near);
    EXPECT_NEAR(round.pitch, k_steepest, k_near);
    expectNear(round.at, c.at);
    expectNear(slid(Camera{}, 1, 2).at, {1, 0, 2});
}

TEST(Camera, GoingRoundAThingKeepsItInItsPlace)
{
    const Scene s = oneBox();
    Shot        shot;
    shot.camera.at    = {.3f, 0, .2f};
    const auto before = seenAt(s, shot, 1.5f, .55f, .45f);
    ASSERT_TRUE(before);
    shot.camera      = orbited(shot.camera, before->point, 20, -15);
    const auto after = seenAt(s, shot, 1.5f, .55f, .45f);
    ASSERT_TRUE(after);
    expectNear(after->point, before->point);
    EXPECT_NEAR(after->distance, before->distance, k_near);

    const Camera nearer = neared(shot.camera, after->point, .5f);
    shot.camera         = nearer;
    EXPECT_NEAR(seenAt(s, shot, 1.5f, .55f, .45f)->distance, before->distance / 2, k_near);
    EXPECT_GT(std::hypot(neared(nearer, after->point, 5).at.x - after->point.x, neared(nearer, after->point, 5).at.y - after->point.y), 0) << "never into it";
    expectNear(neared(nearer, nearer.at, 1).at, nearer.at);
}

TEST(Lens, EachLaysTheWorldOnThePictureItsOwnWay)
{
    const Scene s = oneBox();
    Shot        shot;
    const auto  point = [&](float aspect, float x, float y) {
        const auto seen = seenAt(s, shot, aspect, x, y);
        return seen ? seen->point : Vec3{99, 99, 99};
    };
    // The box's front is at 4 m: with 90 degrees across, the picture is 8 m wide there.
    shot.camera.width = 90;
    expectNear(point(2, .5f, .5f), {0, 4, 0});
    expectNear(point(2, .6f, .5f), {.8f, 4, 0});
    expectNear(point(2, .5f, .3f), {0, 4, .8f});
    expectNear(point(.5f, .5f, .4f), {0, 4, .8f}); // a tall one: 90 degrees down
    shot.camera.roll = 90;
    expectNear(point(1, .6f, .5f), {0, 4, .8f});
    shot.camera.roll = 0;

    shot.camera.lens = Lens::Panorama; // a tenth of 90 degrees to the right
    expectNear(point(2, .6f, .5f), {4 * std::tan(9 * 3.14159265f / 180), 4, 0});
    expectNear(point(.5f, .5f, .4f), {0, 4, 4 * std::tan(9 * 3.14159265f / 180)});

    shot.camera.lens  = Lens::Fisheye; // its corner is half of what it takes in
    shot.camera.width = 24;
    const Vec3 corner = point(1, 0, 0);
    EXPECT_NEAR(std::hypot(corner.x, corner.z), 4 * std::tan(12 * 3.14159265f / 180), k_near);
    expectNear(point(1, .5f, .5f), {0, 4, 0});
}

TEST(Lens, KeptVerticalsStayUpright)
{
    const Scene s = oneBox();
    Shot        shot;
    shot.camera.pitch = -10;
    const auto left   = [&](int row) {
        const auto marks = marksInRow(draw(s, shot, small(200, 200))->ink, 200, row);
        return marks.empty() ? -1 : marks.front();
    };
    EXPECT_NE(left(50), left(100));
    shot.camera.keepVerticals = true;
    EXPECT_EQ(left(50), left(100));
}

TEST(Shot, OneVersionOfEachThingIsShownUnlessHidden)
{
    const Scene s = room();
    Shot        shot;
    shot.camera.at = {0, -2, 1.5f};
    auto now       = drawn(s, shot);
    EXPECT_TRUE(has(now, "door@shut") && !has(now, "door@open") && has(now, "Mara@stands") && has(now, "table"));
    shot.versions = {{"door", "open"}, {"door", "ajar"}, {"ghost", "seen"}, {"Mara", "waves"}};
    shot.hidden   = {"Mara", "table", "nobody"};
    shot.light.sources = {"table", "candle"};
    now           = drawn(s, shot);
    EXPECT_TRUE(!has(now, "door@shut") && has(now, "door@open") && !has(now, "Mara@waves") && !has(now, "table") && has(now, "floor"));
    EXPECT_EQ(missingNames(s, shot), (std::vector<std::string>{"door@ajar", "ghost@seen", "nobody", "candle"}));
}

TEST(Shot, WhatTheCameraStandsInIsNotDrawn)
{
    const Scene s = room();
    Shot        shot;
    shot.camera.at = {.1f, .2f, .75f};
    EXPECT_FALSE(has(drawn(s, shot), "table"));
    EXPECT_TRUE(has(drawn(s, shot), "floor"));
    shot.camera.at = {.1f, .2f, .9f};
    EXPECT_TRUE(has(drawn(s, shot), "table"));

    GlbBuilder hall; // one object for the whole room: standing in it is not standing in its walls
    std::string parts;
    for (const float x : {-2.f, 2.f})
        parts += std::to_string(hall.node("\"mesh\":" + std::to_string(hall.box({x, -2, 0}, {x + .1f, 2, 2})), false)) + ",";
    parts.pop_back();
    hall.node("\"name\":\"hall\",\"children\":[" + parts + "]");
    hall.box("cup", {0, 1, 0}, {.1f, 1.1f, .1f});
    shot.camera.at = {0, 0, 1};
    EXPECT_EQ(drawn(Scene::read(hall.write()), shot), (std::vector<std::string>{"hall", "cup"}));
}

TEST(Shot, AStartSeesItsSubject)
{
    const Scene s = room();
    for (const Start start : {Start::EyeLevel, Start::Low, Start::Above, Start::Close})
        for (const char* subject : {"", "table"}) {
            Shot from;
            from.versions = {{"Mara", "waves"}};
            const Shot shot = startingShot(s, start, 1.6f, from, subject);
            const auto seen = seenAt(s, shot, 1.6f, .5f, .5f);
            ASSERT_TRUE(seen);
            EXPECT_EQ(s.objects()[seen->object].name, *subject ? "table" : "Mara") << static_cast<int>(start);
            EXPECT_EQ(shot.versions.size(), 1u) << "what was chosen stays chosen";
            EXPECT_GT(shot.camera.at.y, -3) << "in the room, not behind its wall";
        }
    const Shot whole = startingShot(s, Start::Whole, 1.6f);
    EXPECT_EQ(whole.hidden, std::vector<std::string>{"front wall"});
    EXPECT_LT(whole.camera.at.y, -3.1f);
    EXPECT_EQ(startingShot(s, Start::Whole, 1.6f, whole).hidden.size(), 1u);
    EXPECT_LT(startingShot(s, Start::Whole, .5f).camera.at.y, whole.camera.at.y) << "from farther, to fit a narrow picture";
    // With nobody there, what is in the middle, or the middle itself.
    Shot nobody;
    nobody.hidden = {"Mara", "door"};
    const Shot at = startingShot(s, Start::EyeLevel, 1.6f, nobody);
    EXPECT_GT(at.camera.at.y, -3);
    EXPECT_EQ(at.hidden.size(), 2u);
    EXPECT_TRUE(seenAt(oneBox(), startingShot(oneBox(), Start::EyeLevel, 1.6f), 1.6f, .5f, .5f));
}

TEST(Draw, LinesGoRoundThingsAndAlongTheirEdges)
{
    const Scene s = oneBox();
    Shot        shot;
    shot.camera.width = 90;
    // The front, 2 m of the 8 m the picture is wide there: a quarter, from three eighths on.
    const auto d = draw(s, shot, small(800, 400));
    ASSERT_TRUE(d);
    ASSERT_EQ(d->ink.size(), 800u * 400u);
    EXPECT_TRUE(d->grid.empty());
    EXPECT_EQ(marksInRow(d->ink, 800, 200), (std::vector<int>{299, 499}));
    EXPECT_EQ(d->ink[200 * 800 + 299], 255);

    shot.camera.at = {2, 0, 0}; // now its right side too: an edge between them, paler
    const auto side = draw(s, shot, small(800, 400));
    const auto row  = marksInRow(side->ink, 800, 200);
    ASSERT_EQ(row.size(), 3u);
    EXPECT_LT(side->ink[static_cast<std::size_t>(200 * 800 + row[1])], 255);

    DrawOptions wide = small(800, 400);
    wide.line        = 4;
    EXPECT_EQ(marksInRow(draw(s, shot, wide)->ink, 800, 200).size(), 12u);
}

TEST(Draw, AWallOfTwoPiecesHasNoSeam)
{
    GlbBuilder b;
    b.box("left half", {-4, 4, -4}, {0, 5, 4});
    b.box("right half", {0, 4, -4}, {4, 5, 4});
    b.box("shelf", {-4, 3.8f, 1}, {4, 4, 1.1f});
    const Scene s = Scene::read(b.write());
    Shot        shot;
    const auto  d = draw(s, shot, small(300, 300));
    EXPECT_TRUE(marksInRow(d->ink, 300, 200).empty());
    EXPECT_GT(std::ranges::max(d->ink), 0) << "the shelf has its lines";
}

TEST(Draw, AnEdgeThatLiesInAnotherSurfaceLeavesNoSpecks)
{
    GlbBuilder b; // a wall that ends at the very height of the sill before it, and a little under it
    b.box("wall", {-20, 4, -20}, {20, 5, -1});
    b.box("sill", {-20, 2, -1.1f}, {20, 4.5f, -1});
    const Scene s = Scene::read(b.write());
    Shot        shot;
    shot.camera.width = 60;
    constexpr int k_width = 8;
    DrawOptions   o       = small(k_width, 200);
    o.shade               = false;
    // Down in steps, so that some rays meet the edge as near as can be.
    for (int i = 0; i < 200; ++i) {
        shot.camera.pitch = -20 - static_cast<float>(i) * .001f;
        const auto d      = draw(s, shot, o);
        // The wall's edge is at row 82, between the end of its top and that of the sill.
        EXPECT_EQ(std::accumulate(d->ink.begin() + k_width * 77, d->ink.begin() + k_width * 114, 0), 0) << i;
    }
}

TEST(Draw, TwoRoundThingsInOnePlaceAreOne)
{
    constexpr int      k_sides = 5;
    GlbBuilder         b; // half a pipe of a few flat sides, its normals round, twice
    std::vector<float> points, normals;
    const auto         corner = [&](int step, float z) {
        const float a = static_cast<float>(step) * 3.14159265f / k_sides;
        points.insert(points.end(), {std::cos(a), z, -4 + std::sin(a)});
        normals.insert(normals.end(), {std::cos(a), 0, std::sin(a)});
    };
    for (int i = 0; i < k_sides; ++i)
        for (const auto& [step, z] : {std::pair{i, -9.f}, {i + 1, -9.f}, {i + 1, 9.f}, {i, -9.f}, {i + 1, 9.f}, {i, 9.f}})
            corner(step, z);
    const std::string piece = "{\"attributes\":{\"POSITION\":" + std::to_string(b.points(points)) + ",\"NORMAL\":" + std::to_string(b.points(normals)) + "}}";
    b.meshes += "{\"primitives\":[" + piece + "]},";
    b.node("\"mesh\":0,\"name\":\"pipe\"");
    b.node("\"mesh\":0,\"name\":\"pipe\",\"rotation\":[0,0.0000001,0,1]");
    const auto d = draw(Scene::read(b.write()), {}, small(1200, 100));
    for (int y = 0; y < 100; ++y)
        EXPECT_EQ(marksInRow(d->ink, 1200, y).size(), 2u) << "its two sides, row " << y;
}

TEST(Draw, OfTwoLinesSideBySideTheWeakerGoes)
{
    GlbBuilder b; // a board stands out of the wall by so little that its side is a sliver
    b.box("wall", {-10, 4, -10}, {10, 5, 10});
    b.box("board", {.5f, 3.85f, -10}, {2, 4, 10});
    b.box("cord", {-1.012f, 3, -10}, {-1, 3.001f, 10});
    const Scene s = Scene::read(b.write());
    Shot        shot;
    shot.camera.width = 90;
    const auto lines  = [&](float line) {
        DrawOptions o = small(1600, 40);
        o.line        = line;
        std::vector<int> out;
        for (const int x : marksInRow(draw(s, shot, o)->ink, 1600, 20))
            if (out.empty() || x > out.back() + 1)
                out.push_back(x);
            else
                out.back() = x;
        return out;
    };
    EXPECT_EQ(lines(1).size(), 5u) << "a cord of two sides, the board's near side with its edge, its far side";
    const auto thick = lines(2);
    ASSERT_EQ(thick.size(), 4u) << "too near for lines so thick: the board's edge goes";
    EXPECT_NEAR(thick[2], 899, 2) << "where it leaves the wall";
}

TEST(Draw, TheMoreLightsMissAPlaceTheDarkerItIs)
{
    GlbBuilder b;
    b.box("floor", {-10, -10, -1}, {10, 10, 0});
    b.box("roof", {-1, 4, 2}, {1, 6, 2.1f});
    b.box("bulb@low", {-.1f, 4.9f, 1.4f}, {.1f, 5.1f, 1.6f});
    b.box("bulb@away", {-.1f, 4.9f, -8}, {.1f, 5.1f, -7});
    b.box("star", {-.1f, 4.9f, 8}, {.1f, 5.1f, 9});
    const Scene s = Scene::read(b.write());
    Shot        shot;
    shot.camera = aimed(Camera{{0, -2, 1.5f}}, {0, 5, 0});
    shot.light  = {true, 0, 90, {}}; // the sun right above
    shot.hidden = {"bulb", "star"};
    const auto shadeAt = [&](Vec3 p) {
        constexpr int k_side  = 100;
        float         nearest = .2f; // metres: about what a pixel holds there
        int           found   = -1;
        const auto    d       = draw(s, shot, small(k_side, k_side));
        for (int y = 0; y < k_side; ++y)
            for (int x = 0; x < k_side; ++x)
                if (const auto seen = seenAt(s, shot, 1, (static_cast<float>(x) + .5f) / k_side, (static_cast<float>(y) + .5f) / k_side)) {
                    const float off = std::hypot(seen->point.x - p.x, seen->point.y - p.y, seen->point.z - p.z);
                    if (off < nearest) {
                        nearest = off;
                        found   = d->shade[static_cast<std::size_t>(y * k_side + x)];
                    }
                }
        return found;
    };
    EXPECT_EQ(shadeAt({0, 5, 0}), 255) << "under the roof";
    EXPECT_EQ(shadeAt({1.5f, 5, 0}), 0);
    constexpr int k_oneOfTwo = 64, k_oneOfThree = 28, k_twoOfThree = 113; // of 255, the share squared
    shot.light.sources = {"bulb", "nobody"};
    EXPECT_EQ(shadeAt({0, 5, 0}), k_oneOfTwo) << "the bulb shines there, hidden as it is, and the sun does not";
    EXPECT_EQ(shadeAt({1.5f, 5, 0}), 0) << "both do";
    shot.light.sources = {"bulb", "star"};
    EXPECT_EQ(shadeAt({0, 5, 0}), k_twoOfThree) << "the star is over the roof";
    shot.versions = {{"bulb", "away"}};
    EXPECT_EQ(shadeAt({0, 5, 0}), 255) << "it shines from where its version is: under the floor";
    EXPECT_EQ(shadeAt({1.5f, 5, 0}), k_oneOfThree);
}

TEST(Draw, WhereNoLightReachesThereIsNoShadow)
{
    const Scene s = room();
    Shot        shot;
    shot.camera     = Camera{{0, -2, 1.5f}};
    shot.light.sun  = false;
    const auto dark = draw(s, shot, small(60, 40));
    EXPECT_FALSE(dark->lit);
    EXPECT_EQ(std::ranges::max(dark->shade), 0);
    EXPECT_GT(std::ranges::max(dark->ink), 0);
    shot.light.sources = {"table"};
    const auto lit     = draw(s, shot, small(60, 40));
    EXPECT_TRUE(lit->lit);
    EXPECT_EQ(std::ranges::max(lit->shade), 255);
}

TEST(Draw, ASheetIsLitTheSameFromBehind)
{
    GlbBuilder b; // facing +y, away from the camera and the lamp behind it
    const int  points = b.points({-1, -1, -4, -1, 1, -4, 1, 1, -4}), normals = b.points({0, 0, -1, 0, 0, -1, 0, 0, -1});
    b.meshes += "{\"primitives\":[{\"attributes\":{\"POSITION\":" + std::to_string(points) + ",\"NORMAL\":" + std::to_string(normals) + "}}]},";
    b.node("\"mesh\":0");
    b.box("lamp", {-.1f, -.1f, -.1f}, {.1f, .1f, .1f}); // the camera is in it
    Shot shot;
    shot.light   = {false, 0, 0, {"lamp"}};
    const auto d = draw(Scene::read(b.write()), shot, small(100, 100));
    EXPECT_EQ(d->shade[52 * 100 + 48], 0);
}

TEST(Draw, WhereNormalsCancelOutTheTrianglesOwnCounts)
{
    GlbBuilder b; // a sheet before the camera: halfway across it, its corners' normals add up to nothing
    const int  points = b.points({-1, -1, -4, 1, -1, -4, -1, 3, -4}), normals = b.points({0, 0, 1, 0, 0, -1, 0, 0, 1});
    b.meshes += "{\"primitives\":[{\"attributes\":{\"POSITION\":" + std::to_string(points) + ",\"NORMAL\":" + std::to_string(normals) + "}}]},";
    b.node("\"mesh\":0");
    Shot shot;
    shot.camera       = Camera{};
    shot.light        = {true, 180, 10, {}}; // from behind the camera
    constexpr int k_side = 61;               // odd: a ray goes right down the middle
    DrawOptions   o      = small(k_side, k_side);
    o.occlusion          = true;
    const auto d         = draw(Scene::read(b.write()), shot, o);
    EXPECT_TRUE(d->lit);
    EXPECT_EQ(std::ranges::max(d->shade), 0);
    EXPECT_EQ(std::ranges::max(d->occlusion), 0);
}

TEST(Draw, AThingThatShinesStandsNotInItsOwnLight)
{
    GlbBuilder b;
    b.box("floor", {-3, -3, -1}, {3, 3, 0});
    b.box("lamp", {-.2f, 1.8f, 1}, {.2f, 2.2f, 1.4f}); // its middle is shut in on all sides
    const Scene s = Scene::read(b.write());
    Shot        shot;
    shot.camera  = aimed(Camera{{0, -1, 1.6f}}, {0, 2, .6f});
    shot.light   = {false, 0, 0, {"lamp"}};
    const auto d = draw(s, shot, small(60, 60));
    EXPECT_TRUE(d->lit);
    const auto at = [&](float x, float y) { return d->shade[static_cast<std::size_t>(y * 60) * 60 + static_cast<std::size_t>(x * 60)]; };
    ASSERT_EQ(s.objects()[seenAt(s, shot, 1, .5f, .4f)->object].name, "lamp");
    EXPECT_EQ(at(.5f, .4f), 0) << "its own side";
    ASSERT_EQ(s.objects()[seenAt(s, shot, 1, .5f, .7f)->object].name, "floor");
    EXPECT_EQ(at(.5f, .7f), 0) << "the floor before it";
}

TEST(Draw, ShadowEndsInOneLineAcrossARoundThingOfFewSides)
{
    constexpr int      k_round = 16, k_up = 10; // sides
    constexpr float    k_pi    = 3.14159265f, k_away = 5;
    constexpr Vec3     k_light{.6124f, .3536f, .7071f};  // towards both lights: from behind, 45 degrees up
    constexpr float    k_facing = .05f, k_rim = .03f; // cosines: where light no longer reaches, and how far off that may be drawn
    constexpr float    k_ground = -.7f, k_touching = .005f; // metres
    GlbBuilder         b;
    b.box("lamp", {60.2f, 39.4f, 69.7f}, {62.2f, 41.4f, 71.7f});
    b.box("ground", {-9, -9, -9}, {9, 9, k_ground});
    std::vector<float> points, normals; // of a ball, the normals round
    const auto         corner = [&](int side, int ring) {
        const float a = static_cast<float>(side) * 2 * k_pi / k_round, up = static_cast<float>(ring) * k_pi / k_up;
        const float x = std::sin(up) * std::cos(a), y = std::cos(up), z = std::sin(up) * std::sin(a);
        points.insert(points.end(), {x, y, z - k_away});
        normals.insert(normals.end(), {x, y, z});
    };
    for (int side = 0; side < k_round; ++side)
        for (int ring = 0; ring < k_up; ++ring)
            for (const auto& [s, r] : {std::pair{side, ring}, {side + 1, ring}, {side + 1, ring + 1}, {side, ring}, {side + 1, ring + 1}, {side, ring + 1}})
                corner(s, r);
    b.meshes += "{\"primitives\":[{\"attributes\":{\"POSITION\":" + std::to_string(b.points(points)) + ",\"NORMAL\":" + std::to_string(b.points(normals)) + "}}]},";
    b.node("\"mesh\":2,\"name\":\"ball\"");
    const Scene   s = Scene::read(b.write());
    constexpr int k_side = 100;
    Shot          shot;
    shot.camera.width = 30;
    shot.hidden       = {"lamp", "ground"}; // the lamp is in the way of the sun
    for (const Light& light : {Light{true, 60, 45, {}}, Light{false, 0, 0, {"lamp"}}}) {
        shot.light      = light;
        const auto d    = draw(s, shot, small(k_side, k_side));
        int        lit = 0, dark = 0;
        for (int y = 0; y < k_side; ++y)
            for (int x = 0; x < k_side; ++x)
                if (const auto seen = seenAt(s, shot, 1, (static_cast<float>(x) + .5f) / k_side, (static_cast<float>(y) + .5f) / k_side)) {
                    const Vec3  out{seen->point.x, seen->point.y - k_away, seen->point.z};
                    const float towards = (out.x * k_light.x + out.y * k_light.y + out.z * k_light.z) / std::hypot(out.x, out.y, out.z); // a cosine
                    const bool  shaded  = d->shade[static_cast<std::size_t>(y * k_side + x)] > 0;
                    dark += shaded && towards > k_facing + k_rim;
                    lit += !shaded && towards < k_facing - k_rim;
                }
        EXPECT_EQ(dark, 0) << "before the shadow's rim on a round ball";
        EXPECT_EQ(lit, 0) << "past it";
    }
    shot.light        = {true, 180, 10, {}}; // from behind the camera, on the ball's lower half too
    shot.camera       = aimed(Camera{}, {0, k_away - .7f, k_ground});
    shot.camera.width = 10; // near enough for its foot to show
    const auto whole  = draw(s, shot, small(k_side, k_side));
    shot.hidden          = {"lamp"};
    const auto  standing = draw(s, shot, small(k_side, k_side));
    int         darker = 0, compared = 0;
    for (int y = 0; y < k_side; ++y)
        for (int x = 0; x < k_side; ++x) {
            const auto seen = seenAt(s, shot, 1, (static_cast<float>(x) + .5f) / k_side, (static_cast<float>(y) + .5f) / k_side);
            if (!seen || s.objects()[seen->object].name != "ball" || seen->point.z < k_ground + k_touching)
                continue;
            const auto at = static_cast<std::size_t>(y * k_side + x);
            ++compared;
            darker += standing->shade[at] > whole->shade[at];
        }
    EXPECT_GT(compared, 0);
    EXPECT_EQ(darker, 0) << "at its foot, where the round surface is under the ground";
}

TEST(Draw, WhatIsShutInIsToldWhateverTheLightsDo)
{
    GlbBuilder b; // a long wall on a floor
    b.box("floor", {-30, -30, -1}, {30, 10, 0});
    b.box("wall", {-30, 4, 0}, {30, 5, 9});
    const Scene   s = Scene::read(b.write());
    constexpr int k_side = 60;
    Shot          shot;
    shot.camera       = aimed(Camera{{0, 0, 1.5f}}, {0, 4, .5f});
    shot.camera.width = 60;
    DrawOptions o     = small(k_side, k_side);
    o.fineness        = 2;
    const auto without = draw(s, shot, o);
    EXPECT_TRUE(without->occlusion.empty());
    o.occlusion     = true;
    const auto with = draw(s, shot, o);
    EXPECT_EQ(with->ink, without->ink);
    EXPECT_EQ(with->shade, without->shade);

    constexpr int   k_streak = 6, k_half = 128, k_nearHalf = 12; // of 255
    constexpr float k_foot = .05f, k_open = 1.05f;                // metres from where they meet: right by it, and past what is looked for
    int             feet = 0, open = 0;
    for (int y = 0; y < k_side; ++y) {
        const auto at   = [&](int x) { return static_cast<int>(with->occlusion[static_cast<std::size_t>(y * k_side + x)]); };
        int        low = 255, high = 0;
        for (int x = 0; x < k_side; ++x) {
            low  = std::min(low, at(x));
            high = std::max(high, at(x));
        }
        EXPECT_LE(high - low, k_streak) << "it is the same all along the wall, row " << y;
        const auto  seen = seenAt(s, shot, 1, .5f, (static_cast<float>(y) + .5f) / k_side);
        const float off  = std::max(seen->point.z, 4 - seen->point.y);
        if (off < k_foot) {
            ++feet;
            EXPECT_NEAR(at(k_side / 2), k_half, k_nearHalf) << "half of what is round it";
        } else if (off > k_open) {
            ++open;
            EXPECT_EQ(high, 0);
        }
    }
    EXPECT_GT(feet, 0);
    EXPECT_GT(open, 0);

    shot.light.sun  = false;
    o.shade         = false;
    const auto dark = draw(s, shot, o);
    EXPECT_EQ(dark->occlusion, with->occlusion);
    EXPECT_TRUE(dark->shade.empty());
}

TEST(Draw, TheGridIsHalfAMetreToASquareOrAsAsked)
{
    GlbBuilder b;
    b.box("wall", {-10, 4, -10}, {10, 5, 10});
    const Scene s = Scene::read(b.write());
    Shot        shot;
    shot.camera.width = 90; // 8 m of it across 800 pixels
    DrawOptions o     = small(800, 800);
    o.grid            = true;
    const auto d      = draw(s, shot, o);
    const auto row    = marksInRow(d->grid, 800, 425);
    ASSERT_GE(row.size(), 14u);
    for (std::size_t i = 1; i < row.size(); ++i)
        EXPECT_NEAR(row[i] - row[i - 1], 50, 1);
    o.gridEvery      = 2;
    const auto apart = marksInRow(draw(s, shot, o)->grid, 800, 425);
    ASSERT_GE(apart.size(), 3u);
    for (std::size_t i = 1; i < apart.size(); ++i)
        EXPECT_NEAR(apart[i] - apart[i - 1], 200, 1);
    EXPECT_EQ(std::accumulate(d->ink.begin(), d->ink.end(), 0), 0);
}

TEST(Draw, ASubjectIsToldFromTheRest)
{
    // Two people on a floor before a far wall, seen from a little above: a low table stands before the first one's legs.
    GlbBuilder b;
    b.box("floor", {-10, 0, -1}, {10, 20, 0});
    b.box("wall", {-10, 20, 0}, {10, 21, 10});
    b.box("table", {-2, 3, 0}, {0, 3.2f, .6f});
    b.box("Mara@stands", {-1.4f, 5, 0}, {-.6f, 5.4f, 1.8f});
    b.box("Mara@sits", {-1.4f, 5, 0}, {-.6f, 5.4f, 1.2f});
    b.box("Jon", {1, 5, 0}, {1.8f, 5.4f, 1.8f});
    const Scene s = Scene::read(b.write());
    Shot        shot;
    shot.camera.at    = {0, 0, 1.6f};
    shot.camera.pitch = -10;
    constexpr int k_width = 600, k_height = 400;
    const auto    picture = [&](std::vector<std::string> subjects, int fineness = 2) {
        DrawOptions o = small(k_width, k_height);
        o.fineness    = fineness;
        o.subjects    = std::move(subjects);
        return *draw(s, shot, o);
    };
    const Drawing plain = picture({}), d = picture({"nobody", "Mara", "Jon"});
    EXPECT_TRUE(plain.seen.empty());
    EXPECT_TRUE(plain.lined.empty());
    EXPECT_EQ(d.ink, plain.ink) << "telling them apart changes nothing in the picture";
    EXPECT_EQ(d.shade, plain.shade);

    std::vector<std::optional<Seen>> met; // at each pixel's middle
    for (int y = 0; y < k_height; ++y)
        for (int x = 0; x < k_width; ++x)
            met.push_back(seenAt(s, shot, static_cast<float>(k_width) / k_height, (static_cast<float>(x) + .5f) / k_width, (static_cast<float>(y) + .5f) / k_height));
    for (const int fineness : {1, 3}) {
        const Drawing p = picture({"nobody", "Mara", "Jon"}, fineness);
        int           pixels = 0;
        for (int y = 0; y < k_height; ++y)
            for (int x = 0; x < k_width; ++x) {
                const auto at   = static_cast<std::size_t>(y * k_width + x);
                const auto name = met[at] ? s.objects()[met[at]->object].name : "";
                if (p.ink[at] == 0) { // a line's own pixels may be on either side of the edge
                    EXPECT_EQ(p.seen[at], name == "Mara" ? 2 : name == "Jon" ? 3 : 0) << x << ", " << y;
                    EXPECT_EQ(p.lined[at], 0) << x << ", " << y;
                }
                pixels += p.seen[at] > 0 ? 1 : 0;
            }
        EXPECT_GT(pixels, 1000);
    }

    // Whose the lines are, down through the middle of each and across their sides.
    const auto at = [&](float x, float y, float z) { // where a point of the scene is in the picture
        for (int i = 0; i < k_width * k_height; ++i)
            if (const auto& seen = met[static_cast<std::size_t>(i)]; seen && std::hypot(seen->point.x - x, seen->point.y - y, seen->point.z - z) < .02f)
                return std::pair{i % k_width, i / k_width};
        ADD_FAILURE() << "not seen: " << x << ", " << y << ", " << z;
        return std::pair{k_width / 2, k_height / 2};
    };
    const auto linesAround = [&](std::pair<int, int> place) { // whose lines are within a few pixels
        std::vector<int>  out;
        constexpr int     k_round = 4;
        for (int y = place.second - k_round; y <= place.second + k_round; ++y)
            for (int x = place.first - k_round; x <= place.first + k_round; ++x)
                if (const auto pixel = static_cast<std::size_t>(y * k_width + x); d.ink[pixel] > 0 && !has(out, d.lined[pixel]))
                    out.push_back(d.lined[pixel]);
        return out;
    };
    using Whose = std::vector<int>;
    EXPECT_EQ(linesAround(at(-1.39f, 5, 1)), Whose{2}) << "before the wall and the floor far behind, the line is hers";
    EXPECT_EQ(linesAround(at(1.4f, 5, .02f)), Whose{3}) << "where he stands on the floor it is his, though the floor there is nearer";
    EXPECT_EQ(linesAround(at(-1, 3, .59f)), Whose{0}) << "the table before her keeps its own";
}

TEST(Draw, WhatWasSeenBeforeIsNotSeenNow)
{
    const Scene s = room();
    Shot        with, without;
    with.camera = without.camera = aimed(Camera{{1.5f, -2.5f, 1.6f}}, {-1, 1, .8f});
    without.hidden               = {"Mara"};
    const DrawOptions o          = small(80, 60);
    const auto        sees       = [&](const Shot& shot) { return *draw(s, shot, o); };
    const Drawing     first = sees(with), other = sees(without);
    EXPECT_NE(first.ink, other.ink);
    EXPECT_EQ(sees(with).ink, first.ink);
    EXPECT_EQ(sees(without).ink, draw(room(), without, o)->ink) << "as in a scene that showed nothing else before";

    // And from several threads at once, each with its own.
    std::vector<std::thread> threads;
    for (int i = 0; i < 4; ++i)
        threads.emplace_back([&, i] {
            for (int n = 0; n < 5; ++n)
                EXPECT_EQ(sees(i % 2 ? with : without).ink, (i % 2 ? first : other).ink);
        });
    for (std::thread& t : threads)
        t.join();
}

TEST(Draw, ItIsTheSameHoweverManyThreadsDrawIt)
{
    const Scene s = room();
    Shot        shot;
    shot.camera = aimed(Camera{{1.5f, -2.5f, 1.6f}}, {-1, 1, .8f});
    DrawOptions o;
    o.width         = 80;
    o.height        = 45;
    o.line          = 3;
    o.grid          = true;
    o.occlusion     = true;
    o.subjects      = {"Mara"};
    o.threads       = 1;
    const auto one  = draw(s, shot, o);
    o.threads       = 7;
    const auto many = draw(s, shot, o);
    EXPECT_EQ(one->ink, many->ink);
    EXPECT_EQ(one->shade, many->shade);
    EXPECT_EQ(one->grid, many->grid);
    EXPECT_EQ(one->occlusion, many->occlusion);
    EXPECT_EQ(one->seen, many->seen);
    EXPECT_EQ(one->lined, many->lined);
}

TEST(Inside, ItTellsHowADrawingWasMadeAndChangesNothingOfIt)
{
    constexpr int k_side = 41, k_middle = k_side / 2 * k_side + k_side / 2; // pixels
    const Scene   s = oneBox(); // its front is 4 m away
    Shot          shot;
    shot.camera.width = 60;
    DrawOptions o = small(k_side, k_side);
    o.occlusion = o.grid = true;
    const auto plain     = draw(s, shot, o);

    Inside times;
    EXPECT_EQ(draw(s, shot, o, {}, times)->ink, plain->ink);
    for (const Inside::Time t : {times.looking, times.lines, times.pixels})
        EXPECT_GT(t, Inside::Time{});
    EXPECT_TRUE(times.distance.empty());

    Inside all;
    all.pictures      = true;
    const auto same   = draw(s, shot, o, {}, all);
    EXPECT_EQ(same->ink, plain->ink);
    EXPECT_EQ(same->shade, plain->shade);
    EXPECT_EQ(same->grid, plain->grid);
    EXPECT_EQ(same->occlusion, plain->occlusion);
    EXPECT_NEAR(all.distance[k_middle], 4, k_near);
    expectNear(all.facing[k_middle], {0, -1, 0});
    EXPECT_TRUE(std::isinf(all.distance[0])) << "beside the box";
    expectNear(all.facing[0], {});
    for (const auto& away : {all.strays, all.slivers})
        EXPECT_EQ(away, std::vector<std::uint8_t>(k_side * k_side)) << "nothing was";
}

TEST(Inside, ItTellsALineThatWasTooNearToAnother)
{
    GlbBuilder b; // a board stands out of the wall by so little that its side is a sliver
    b.box("wall", {-10, 4, -10}, {10, 5, 10});
    b.box("board", {.5f, 3.85f, -10}, {2, 4, 10});
    const Scene s = Scene::read(b.write());
    Shot        shot;
    shot.camera.width = 90;
    DrawOptions o     = small(1600, 40);
    o.line            = 2;
    Inside inside;
    inside.pictures = true;
    const auto d    = draw(s, shot, o, {}, inside);
    const auto gone = marksInRow(inside.slivers, 1600, 20);
    ASSERT_EQ(gone.size(), 2u) << "one line, two pixels wide";
    EXPECT_NEAR(gone[0], 904, 3) << "the board's edge";
    EXPECT_EQ(d->ink[static_cast<std::size_t>(20 * 1600 + gone[1])], 0);

    Inside byMany;
    byMany.pictures = true;
    o.threads        = 4;
    EXPECT_EQ(draw(s, shot, o, {}, byMany)->ink, d->ink);
    EXPECT_EQ(byMany.slivers, inside.slivers);
    EXPECT_TRUE(std::ranges::equal(byMany.distance, inside.distance, [](float one, float other) { return std::fabs(one - other) < k_near; }));

    // Its far side, where the wall behind shows at once: some pixel there stands past the limit, and the board's front is short of it.
    o.fineness = 4;
    bool past  = false;
    for (int x = 1200; x < 1230; ++x) {
        const auto gap = gapAt(s, shot, o, x, 20);
        past |= gap && gap->step > gap->stepOfLine;
    }
    EXPECT_TRUE(past);
    EXPECT_LT(gapAt(s, shot, o, 1100, 20)->step, gapAt(s, shot, o, 1100, 20)->stepOfLine);
}

TEST(Inside, TheGapOfAPixelSaysHowFarItIsFromALine)
{
    constexpr int   k_side = 41;
    constexpr float k_degrees = .1f;
    GlbBuilder      b;
    b.box("box", {-1, 4, -1}, {1, 6, 1});
    const Scene s = Scene::read(b.write());
    Shot        shot;
    shot.camera.at    = {3, 3, 0}; // it sees the front and the right side
    shot.camera       = aimed(shot.camera, {1, 4, 0});
    shot.camera.width = 60;
    DrawOptions o     = small(k_side, k_side);
    o.fineness        = 2;
    float most = 0, least = 180;
    for (int x = k_side / 2 - 1; x <= k_side / 2 + 1; ++x) {
        const auto gap = gapAt(s, shot, o, x, k_side / 2);
        ASSERT_TRUE(gap);
        EXPECT_LT(gap->step, gap->stepOfLine);
        most  = std::max(most, gap->turn);
        least = std::min(least, gap->turn);
    }
    EXPECT_NEAR(most, 90, k_degrees) << "across the corner";
    EXPECT_NEAR(least, 0, k_degrees) << "beside it";
    shot.camera.yaw += 180;
    EXPECT_FALSE(gapAt(s, shot, o, 0, 0)) << "nothing is there";
}

TEST(Draw, ATallPictureHasNoSeamWhereOneBandEnds)
{
    constexpr int k_width = 800, k_height = 5600; // more rays than one band holds: the next begins at row 5000
    const Scene   s = oneBox();
    Shot          shot;
    shot.camera.width = 90;
    shot.camera.at = {.9f, 0, 5000.f / k_height * 8 - 4}; // the box's front, a quarter of a picture 8 m tall there, lies over it
    DrawOptions o = small(k_width, k_height);
    o.line        = 3;
    o.shade       = false;
    const auto d  = draw(s, shot, o);
    for (int y = 4995; y < 5005; ++y) {
        const auto row = marksInRow(d->ink, k_width, y);
        EXPECT_EQ(row, marksInRow(d->ink, k_width, 4995)) << "row " << y;
        EXPECT_EQ(row.size(), 3u) << "its right side, and nothing beside it";
    }
}

TEST(Draw, ItStopsWhenAskedAndRefusesWhatCannotBeDrawn)
{
    const Scene      s = oneBox();
    std::stop_source stop;
    EXPECT_TRUE(draw(s, {}, small(40, 40), stop.get_token()));
    stop.request_stop();
    EXPECT_FALSE(draw(s, {}, small(40, 40), stop.get_token()));

    DrawOptions bare = small(40, 40);
    bare.shade       = false;
    EXPECT_TRUE(draw(s, {}, bare)->shade.empty());
    EXPECT_TRUE(draw(s, {}, small(1, 1)));

    for (const auto& [width, height, fineness, line] : {std::tuple{0, 9, 1, 1.f}, {9, -1, 1, 1.f}, {9, 9, 0, 1.f}, {9, 9, 9, 1.f}, {9, 9, 1, 0.f}, {9, 9, 1, 25.f}, {9, 9, 1, std::nanf("")}}) {
        DrawOptions o = small(width, height);
        o.fineness    = fineness;
        o.line        = line;
        EXPECT_THROW((void)draw(s, {}, o), std::invalid_argument);
    }
    for (const float every : {0.f, -1.f, std::nanf(""), std::numeric_limits<float>::infinity()}) {
        DrawOptions o = small(9, 9);
        o.gridEvery   = every;
        EXPECT_TRUE(draw(s, {}, o)) << "not asked for, it does not matter";
        o.grid = true;
        EXPECT_THROW((void)draw(s, {}, o), std::invalid_argument);
    }
    DrawOptions crowd = small(9, 9);
    crowd.subjects.assign(255, "box");
    EXPECT_TRUE(draw(s, {}, crowd));
    crowd.subjects.emplace_back("one too many");
    EXPECT_THROW((void)draw(s, {}, crowd), std::invalid_argument);
    Shot away;
    away.camera.yaw = 180;
    EXPECT_FALSE(seenAt(s, away, 1, .5f, .5f));
}
