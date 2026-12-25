/**
 * \file tests/test_scene.cpp
 * \brief Reading a scene: what is taken from a file, and that a wrong one is refused.
 *
 * SPDX-License-Identifier: MIT
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#include "glb_builder.hpp"

#include <glbsketch/scene.hpp>

#include <gtest/gtest.h>

#include <optional>
#include <string>
#include <vector>

using glbsketch::Limits;
using glbsketch::Object;
using glbsketch::Scene;
using glbsketch::SceneError;
using Reason = SceneError::Reason;

namespace {

constexpr float k_near = 1e-5f; //!< Metres.

const std::vector<float> k_square{0, 0, 0, 1, 0, 0, 1, 2, 0, 0, 2, 0}; //!< One wide and two tall, facing the reader.

/// A square as a mesh of two triangles. \return the mesh.
int square(GlbBuilder& b)
{
    return b.mesh(b.points(k_square), ",\"indices\":" + std::to_string(b.indices({0, 1, 2, 0, 2, 3})));
}

std::string withMesh(int mesh, const std::string& name, const std::string& more = "")
{
    return "\"name\":\"" + name + "\",\"mesh\":" + std::to_string(mesh) + more;
}

std::vector<std::string> namesOf(const Scene& s)
{
    std::vector<std::string> out;
    for (const Object& o : s.objects())
        out.push_back(o.version.empty() ? o.name : o.name + "@" + o.version);
    return out;
}

/// Why \p file is refused; none when it is read.
std::optional<Reason> refusal(const Bytes& file, const Limits& limits = {})
{
    try {
        (void)Scene::read(file, limits);
    } catch (const SceneError& e) {
        EXPECT_STRNE(e.what(), "");
        return e.reason();
    }
    return std::nullopt;
}

void expectBox(const glbsketch::Box& box, std::vector<float> want)
{
    const std::vector<float> is{box.low.x, box.low.y, box.low.z, box.high.x, box.high.y, box.high.z};
    for (std::size_t i = 0; i < is.size(); ++i)
        EXPECT_NEAR(is[i], want[i], k_near) << "number " << i;
}

} // namespace

TEST(SceneRead, AnObjectStandsWhereItsNodesPutItWithZUp)
{
    GlbBuilder b;
    const int  mesh = square(b);
    b.node(withMesh(mesh, "wall"));
    // Turned a quarter about the file's upright axis, made twice as tall, moved: inside another that moves it again.
    const int inner = b.node(withMesh(mesh, "x", ",\"rotation\":[0,0.70710678,0,0.70710678],\"scale\":[1,2,1],\"translation\":[3,0,0]"), false);
    b.node("\"name\":\"door\",\"translation\":[0,1,-5],\"children\":[" + std::to_string(inner) + "]");
    const Scene s = Scene::read(b.write());
    ASSERT_EQ(namesOf(s), (std::vector<std::string>{"wall", "door"}));
    EXPECT_EQ(s.triangleCount(), 4u);
    expectBox(s.objects()[0].box, {0, 0, 0, 1, 0, 2});
    expectBox(s.objects()[1].box, {3, 5, 1, 3, 6, 5});
    expectBox(s.box(), {0, 0, 0, 3, 6, 5});
}

TEST(SceneRead, NamesSayVersionsAndAreNeverTheSameTwice)
{
    GlbBuilder b;
    const int  mesh = square(b);
    for (const char* name : {"door@shut", "door @ open", "door", "chair", "chair", "chair (2)", "Mara@sits", "Mara@sits", "@odd", "za\\u017c\\u00f3\\u0142\\u0107"})
        b.node(withMesh(mesh, name));
    b.node("\"mesh\":" + std::to_string(mesh));
    b.node("\"name\":\"camera\"");
    EXPECT_EQ(namesOf(Scene::read(b.write())),
              (std::vector<std::string>{"door@shut", "door@open", "door", "chair", "chair (2)", "chair (2) (2)", "Mara@sits", "Mara@sits (2)", "object 9@odd",
                                        "za\xC5\xBC\xC3\xB3\xC5\x82\xC4\x87", "object 11"}))
        << "the camera is no object";
}

TEST(SceneRead, ASceneWrappedInNodesOfItsOwnIsUnwrapped)
{
    GlbBuilder        b;
    const int         mesh  = square(b);
    const int         table = b.node(withMesh(mesh, "table"), false), cup = b.node(withMesh(mesh, "cup"), false);
    const std::string both  = std::to_string(table) + "," + std::to_string(cup);
    const int         room  = b.node("\"name\":\"room\",\"translation\":[0,3,0],\"children\":[" + both + "]", false);
    b.node("\"name\":\"exporter\",\"translation\":[1,0,0],\"children\":[" + std::to_string(room) + "]");
    b.node("\"name\":\"light\"");
    const Scene s = Scene::read(b.write());
    EXPECT_EQ(namesOf(s), (std::vector<std::string>{"table", "cup"}));
    expectBox(s.objects()[0].box, {1, 0, 3, 2, 0, 5});

    GlbBuilder one; // a name round a single mesh is that object's, not the scene's
    const int  only = one.node(withMesh(square(one), "Mesh.001"), false);
    one.node("\"name\":\"lamp\",\"children\":[" + std::to_string(only) + "]");
    EXPECT_EQ(namesOf(Scene::read(one.write())), std::vector<std::string>{"lamp"});
}

TEST(SceneRead, EveryKindOfTriangleListIsTaken)
{
    const auto count = [](auto make) {
        GlbBuilder b;
        b.node(withMesh(make(b), "a"));
        return Scene::read(b.write()).triangleCount();
    };
    const std::vector<float> strip{0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0};
    EXPECT_EQ(count([&](GlbBuilder& b) { return b.mesh(b.points(k_square), ",\"indices\":" + std::to_string(b.add<std::uint8_t>({0, 1, 2, 0, 2, 3}, b.k_byte, "SCALAR", 1))); }), 2u);
    EXPECT_EQ(count([&](GlbBuilder& b) { return b.mesh(b.points(k_square), ",\"indices\":" + std::to_string(b.add<std::uint32_t>({0, 1, 2}, b.k_uint, "SCALAR", 1))); }), 1u);
    EXPECT_EQ(count([&](GlbBuilder& b) { return b.mesh(b.points(k_square)); }), 1u) << "no indices: three by three, one left over";
    EXPECT_EQ(count([&](GlbBuilder& b) { return b.mesh(b.points(strip), ",\"mode\":5"); }), 2u);
    EXPECT_EQ(count([&](GlbBuilder& b) { return b.mesh(b.points(k_square), ",\"mode\":6"); }), 2u);
    EXPECT_EQ(count([&](GlbBuilder& b) { return b.mesh(b.points(k_square), ",\"indices\":" + std::to_string(b.indices({0, 1, 2, 1, 1, 2, 0, 2, 3}))); }), 2u)
        << "one with no size is left out";
}

TEST(SceneRead, SmallNumbersAreTakenAsTheFileMeansThem)
{
    GlbBuilder b;
    b.more = ",\"extensionsRequired\":[\"KHR_mesh_quantization\",\"KHR_materials_unlit\"],\"extensionsUsed\":[\"KHR_mesh_quantization\",\"KHR_materials_unlit\"]";
    const int at = b.add<std::int16_t>({0, 0, 0, 0, 32767, 0, 0, 0, 0, 32767, 0, 0}, b.k_short, "VEC3", 4, ",\"normalized\":true");
    // Four numbers to a point, the last one unused: said by a stride.
    b.views.insert(b.views.rfind('}'), ",\"byteStride\":8");
    b.node(withMesh(b.mesh(at), "small", ",\"scale\":[2,2,2]"));
    expectBox(Scene::read(b.write()).box(), {0, 0, 0, 2, 0, 2});
}

TEST(SceneRead, AFileThatStartsOnAnOddAddressIsReadTheSame)
{
    GlbBuilder b;
    b.node(withMesh(square(b), "wall"));
    const Bytes file = b.write();
    Bytes       moved(file.size() + 1);
    std::copy(file.begin(), file.end(), moved.begin() + 1);
    EXPECT_EQ(Scene::read(std::span(moved).subspan(1)).triangleCount(), 2u);
}

TEST(SceneRefuse, WhatIsNoSceneIsRefusedWithItsReason)
{
    EXPECT_EQ(refusal({}), Reason::Damaged);
    EXPECT_EQ(refusal(Bytes(100, std::byte{'x'})), Reason::NotGlb);

    const auto made = [](auto change) {
        GlbBuilder b;
        change(b);
        b.node(withMesh(square(b), "wall"));
        return b.write();
    };
    EXPECT_EQ(refusal(made([](GlbBuilder&) {})), std::nullopt);
    EXPECT_EQ(refusal(made([](GlbBuilder& b) { b.more = ",\"extensionsRequired\":[\"KHR_draco_mesh_compression\"]"; })), Reason::Unsupported);
    EXPECT_EQ(refusal(made([](GlbBuilder& b) { b.buffer = "\"byteLength\":64,\"uri\":\"scene.bin\""; })), Reason::Unsupported);
    EXPECT_EQ(refusal(made([](GlbBuilder& b) { b.buffer = "\"byteLength\":64},{\"byteLength\":64"; })), Reason::Unsupported);
    EXPECT_EQ(refusal(made([](GlbBuilder& b) { b.buffer = "\"byteLength\":4096"; })), Reason::Damaged);

    GlbBuilder old;
    old.node(withMesh(square(old), "wall"));
    Bytes first = old.write();
    first[4]    = std::byte{1};
    EXPECT_EQ(refusal(first), Reason::NotGlb) << "glTF 1.0";

    GlbBuilder empty;
    empty.node("\"name\":\"nothing\"");
    empty.node(withMesh(empty.mesh(empty.points(k_square), ",\"mode\":1"), "lines"));
    EXPECT_EQ(refusal(empty.write()), Reason::Empty);
}

TEST(SceneRefuse, DataOutsideTheFileIsNeverRead)
{
    // The views and accessors by hand: 48 bytes of points are there.
    const auto with = [](const std::string& view, const std::string& accessor, const std::string& more = "") {
        GlbBuilder b;
        b.points(k_square);
        b.views     = "{\"buffer\":0," + view + "},";
        b.accessors = "{\"bufferView\":0,\"type\":\"VEC3\"," + accessor + "}," + more;
        b.node(withMesh(b.mesh(0), "wall"));
        return refusal(b.write());
    };
    const std::string all = "\"byteLength\":48", floats = "\"componentType\":5126,\"count\":4", most = "9223372036854775807";
    EXPECT_EQ(with(all, floats), std::nullopt);
    EXPECT_EQ(with(all, "\"componentType\":5126,\"count\":5"), Reason::Damaged);
    EXPECT_EQ(with(all, "\"componentType\":5126,\"count\":0"), Reason::Damaged);
    EXPECT_EQ(with(all, "\"componentType\":5126,\"count\":" + most), Reason::Damaged);
    EXPECT_EQ(with(all, floats + ",\"byteOffset\":4"), Reason::Damaged);
    EXPECT_EQ(with(all, floats + ",\"byteOffset\":" + most), Reason::Damaged);
    EXPECT_EQ(with("\"byteLength\":52", floats), Reason::Damaged);
    EXPECT_EQ(with("\"byteOffset\":4," + all, floats), Reason::Damaged);
    EXPECT_EQ(with("\"byteOffset\":" + most + "," + all, floats), Reason::Damaged);
    EXPECT_EQ(with(all + ",\"byteStride\":" + most, floats), Reason::Damaged);
    // 2^62 * 4 is nothing in 64 bits: what a sum that overflows would let through.
    EXPECT_EQ(with(all + ",\"byteStride\":4", "\"componentType\":5126,\"count\":4611686018427387905"), Reason::Damaged);
    EXPECT_EQ(with("\"byteOffset\":2,\"byteLength\":44", "\"componentType\":5126,\"count\":3"), Reason::Damaged) << "on no address for a float";
    EXPECT_EQ(with(all, "\"componentType\":5126,\"count\":4,\"sparse\":{\"count\":1,\"indices\":{\"bufferView\":0,\"componentType\":5125},\"values\":{\"bufferView\":0}}"),
              Reason::Unsupported);

    GlbBuilder far;
    far.node(withMesh(far.mesh(far.points(k_square), ",\"indices\":" + std::to_string(far.indices({0, 1, 4}))), "wall"));
    EXPECT_EQ(refusal(far.write()), Reason::Damaged) << "a corner that is not there";

    GlbBuilder few; // normals for three of the four points
    const int  points = few.points(k_square), normals = few.points({0, 0, 1, 0, 0, 1, 0, 0, 1});
    few.meshes = "{\"primitives\":[{\"attributes\":{\"POSITION\":" + std::to_string(points) + ",\"NORMAL\":" + std::to_string(normals) + "}}]},";
    few.node(withMesh(0, "wall"));
    EXPECT_EQ(refusal(few.write()), Reason::Damaged);

    GlbBuilder nowhere;
    nowhere.node(withMesh(square(nowhere), "wall", ",\"scale\":[1e999,1,1]"));
    EXPECT_EQ(refusal(nowhere.write()), Reason::Damaged);
}

TEST(SceneRefuse, NodesThatFormNoTreeAreRefused)
{
    GlbBuilder  loop;
    const auto  mesh = square(loop);
    loop.node(withMesh(mesh, "a", ",\"children\":[1]"));
    loop.node("\"name\":\"b\",\"children\":[0]", false);
    EXPECT_EQ(refusal(loop.write()), Reason::Damaged);

    GlbBuilder shared;
    const auto other = square(shared);
    shared.node("\"children\":[2]");
    shared.node("\"children\":[2]");
    shared.node(withMesh(other, "in two places"), false);
    EXPECT_EQ(refusal(shared.write()), Reason::Damaged);
}

TEST(SceneRefuse, AFilePastTheLimitsIsRefused)
{
    GlbBuilder b;
    const int  mesh = square(b);
    b.node(withMesh(mesh, "a"));
    b.node(withMesh(mesh, "b"));
    const Bytes file = b.write();
    Limits      limits{file.size(), 4, 2};
    EXPECT_EQ(refusal(file, limits), std::nullopt);
    limits.triangles = 3;
    EXPECT_EQ(refusal(file, limits), Reason::TooLarge) << "a mesh used twice counts twice";
    limits       = {file.size(), 4, 1};
    EXPECT_EQ(refusal(file, limits), Reason::TooLarge);
    limits       = {file.size() - 1, 4, 2};
    EXPECT_EQ(refusal(file, limits), Reason::TooLarge);
}

TEST(SceneRead, NodesMayHangAsDeepAsTheyLike)
{
    constexpr int k_deep = 200'000; // recursion would run out of stack
    GlbBuilder    b;
    const int     mesh = square(b);
    b.node("\"children\":[1]");
    for (int i = 1; i < k_deep; ++i)
        b.node("\"children\":[" + std::to_string(i + 1) + "]", false);
    b.node(withMesh(mesh, "deep"), false);
    EXPECT_EQ(Scene::read(b.write()).triangleCount(), 2u);
}

TEST(SceneRefuse, NoCutOrChangedByteDoesHarm)
{
    // Read or refused, it does not matter which: never past the file (the sanitizers' build sees that).
    GlbBuilder b;
    const int  points = b.points(k_square), normals = b.points({0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1}), indices = b.indices({0, 1, 2, 0, 2, 3});
    b.meshes = "{\"primitives\":[{\"attributes\":{\"POSITION\":" + std::to_string(points) + ",\"NORMAL\":" + std::to_string(normals)
             + "},\"indices\":" + std::to_string(indices) + "}]},";
    b.node(withMesh(0, "a@b", ",\"translation\":[1,2,3]"));
    b.node("\"children\":[2]");
    b.node(withMesh(0, "c", ",\"matrix\":[1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1]"), false);
    const Bytes file = b.write();
    ASSERT_EQ(refusal(file), std::nullopt);
    for (std::size_t n = 0; n < file.size(); ++n)
        EXPECT_NE(refusal(Bytes(file.begin(), file.begin() + static_cast<std::ptrdiff_t>(n))), std::nullopt) << "cut at " << n;
    for (std::size_t n = 0; n < file.size(); ++n)
        for (const int to : {0x00, 0x01, 0x20, 0x22, 0x2D, 0x30, 0x39, 0x5D, 0x7D, 0x7F, 0x80, 0xFF}) {
            Bytes changed = file;
            changed[n]    = static_cast<std::byte>(to);
            (void)refusal(changed);
        }
}
