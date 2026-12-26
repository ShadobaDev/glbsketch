/**
 * \file tests/test_glb_reader.cpp
 * \brief The triangles a scene is drawn from: which way they face, and what they are of.
 *
 * SPDX-License-Identifier: MIT
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#include "glb_builder.hpp"
#include "glb_reader.hpp"
#include "json_values.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

using glbsketch::SceneData;
using glbsketch::Vec3;

namespace {

constexpr float k_near = 1e-5f; //!< Of a direction one long.

const std::vector<float> k_corner{0, 0, 0, 1, 0, 0, 0, 1, 0}; //!< One triangle, facing the file's z: -y here.

SceneData read(const GlbBuilder& b)
{
    return glbsketch::readGlb(b.write(), {});
}

void expectFacing(Vec3 is, Vec3 want)
{
    EXPECT_NEAR(is.x, want.x, k_near);
    EXPECT_NEAR(is.y, want.y, k_near);
    EXPECT_NEAR(is.z, want.z, k_near);
}

} // namespace

TEST(GlbReader, ASurfaceWithoutNormalsFacesAsItsCornersRun)
{
    for (const int mode : {5, 6}) { // every triangle of a strip and of a fan faces the same way
        GlbBuilder               b;
        const std::vector<float> strip{0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0, 0, 2, 0}, fan{0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0};
        b.node("\"mesh\":" + std::to_string(b.mesh(b.points(mode == 5 ? strip : fan), ",\"mode\":" + std::to_string(mode))));
        const SceneData s = read(b);
        ASSERT_EQ(s.triangles.size(), mode == 5 ? 3u : 2u);
        for (const auto& t : s.triangles)
            for (const Vec3 n : t.normals)
                expectFacing(n, {0, -1, 0});
    }
}

TEST(GlbReader, NormalsStaySquareToAStretchedSurface)
{
    // A slope of one in one, made twice as wide: its normal leans to the upright, and is one long again.
    GlbBuilder  b;
    const float half = std::sqrt(0.5f);
    const int   points = b.points({0, 1, 0, 1, 0, 0, 0, 1, 1}), normals = b.points({half, half, 0, half, half, 0, 0, 0, 0});
    b.meshes = "{\"primitives\":[{\"attributes\":{\"POSITION\":" + std::to_string(points) + ",\"NORMAL\":" + std::to_string(normals) + "}}]},";
    b.node("\"mesh\":0,\"scale\":[2,1,1]");
    const SceneData s = read(b);
    ASSERT_EQ(s.triangles.size(), 1u);
    const Vec3 want{1 / std::sqrt(5.0f), 0, 2 / std::sqrt(5.0f)};
    expectFacing(s.triangles[0].normals[0], want);
    expectFacing(s.triangles[0].normals[1], want);
    // The third is given as nothing: the triangle's own, whichever way its corners run.
    const Vec3 own = s.triangles[0].normals[2];
    EXPECT_NEAR(std::fabs(own.x * want.x + own.y * want.y + own.z * want.z), 1, k_near);
}

TEST(GlbReader, AMirroredSurfaceFacesTheSameWay)
{
    for (const bool given : {false, true}) {
        GlbBuilder        b;
        const std::string at = std::to_string(b.points(k_corner)), facing = std::to_string(b.points({0, 0, 1, 0, 0, 1, 0, 0, 1}));
        b.meshes = "{\"primitives\":[{\"attributes\":{\"POSITION\":" + at + (given ? ",\"NORMAL\":" + facing : "") + "}}]},";
        b.node("\"mesh\":0,\"scale\":[-1,1,1]");
        expectFacing(read(b).triangles.at(0).normals[0], {0, -1, 0});
    }
}

TEST(GlbReader, LinesBesideASurfaceInOneMeshArePassedOver)
{
    GlbBuilder        b;
    const std::string at = std::to_string(b.points(k_corner));
    b.meshes             = "{\"primitives\":[{\"attributes\":{\"POSITION\":" + at + "},\"mode\":1},{\"attributes\":{\"POSITION\":" + at + "}}]},";
    b.node("\"mesh\":0");
    EXPECT_EQ(read(b).triangles.size(), 1u);
}

TEST(JsonValues, WhatIsCutShortIsNoCharacter)
{
    // cgltf refuses such a file, so no scene gets here with it.
    const std::string none = "\xEF\xBF\xBD";
    EXPECT_EQ(glbsketch::jsonText("a\\u12"), "a" + none + "12");
    EXPECT_EQ(glbsketch::jsonText("a\\"), "a" + none);
    EXPECT_EQ(glbsketch::jsonText("\\q"), none);
    EXPECT_EQ(glbsketch_number("null"), 0);
}

TEST(GlbReader, ATriangleKnowsItsObjectAndItsPiece)
{
    GlbBuilder        b;
    const std::string at = std::to_string(b.points(k_corner));
    b.meshes             = "{\"primitives\":[{\"attributes\":{\"POSITION\":" + at + "}},{\"attributes\":{\"POSITION\":" + at + "}}]},";
    b.node("\"mesh\":0");
    b.node("\"mesh\":0");
    const SceneData s = read(b);
    ASSERT_EQ(s.triangles.size(), 4u);
    for (std::uint32_t i = 0; i < 4; ++i) {
        EXPECT_EQ(s.triangles[i].object, i / 2);
        EXPECT_EQ(s.triangles[i].part, i) << "a mesh used twice has its pieces twice";
    }
}
