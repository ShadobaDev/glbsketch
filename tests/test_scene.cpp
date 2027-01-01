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

#include <clocale>
#include <cstdint>
#include <cstring>
#include <optional>
#include <stdexcept>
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

    GlbBuilder taken; // the name the second chair would get is another's already
    const int  other = square(taken);
    for (const char* name : {"chair (2)", "chair", "chair"})
        taken.node(withMesh(other, name));
    EXPECT_EQ(namesOf(Scene::read(taken.write())), (std::vector<std::string>{"chair (2)", "chair", "chair (3)"}));
}

TEST(SceneRead, AnObjectKeepsWhatItsNodeSaysAndWhereThatIs)
{
    GlbBuilder b;
    const int  mesh = square(b);
    b.node("\"name\":\"camera\"");
    b.node(withMesh(mesh, "chair"));
    b.node(withMesh(mesh, "Mara@sits", ",\"extras\":{\"kind\": \"character\"}"));
    const Scene s = Scene::read(b.write());
    ASSERT_EQ(s.objects().size(), 2u);
    EXPECT_EQ(s.objects()[0].extras, "");
    EXPECT_EQ(s.objects()[0].node, 1u) << "the camera before it is no object, but a node";
    EXPECT_EQ(s.objects()[1].extras, "{\"kind\": \"character\"}") << "as it is written";
    EXPECT_EQ(s.objects()[1].node, 2u);
}

TEST(ExtrasWrite, OnlyTheyChange)
{
    const std::string kind = "{\"kind\": \"character\"}";
    // What a node has, what is written, and what it has then: at the start, in the middle, at the end, alone; an extras of a mesh or
    // deeper in, and brackets and quotes in a text, are not taken for it.
    struct Case {
        std::string had, extras, has;
    };
    const std::string rest = "\"name\":\"a \\\"]}\\\\\",\"mesh\":0";
    for (const Case& c : {Case{rest, kind, "\"extras\":" + kind + "," + rest},
                          {rest + ",\"extras\":{\"pose\":[1,{}]}", kind, rest + ",\"extras\":" + kind},
                          {"\"extras\" : 12.5 , " + rest, kind, "\"extras\" : " + kind + " , " + rest},
                          {rest + ",\"extras\":\"old\"", "", rest},
                          {rest + ",\"extras\":true,\"scale\":[1,1,1]", " ", rest + ",\"scale\":[1,1,1]"},
                          {"\"extras\":[],\"mesh\":0", "", "\"mesh\":0"},
                          {rest, "", rest},
                          {rest + ",\"extensions\":{\"extras\":1}", "null", "\"extras\":null," + rest + ",\"extensions\":{\"extras\":1}"}}) {
        const auto file = [](const std::string& members) {
            GlbBuilder b;
            square(b);
            b.node("\"mesh\":0,\"extras\":{\"first\":1}");
            b.node(members);
            b.node("");
            b.more = ",\"unknown to all\":{\"nodes\":[1.50]}";
            return b.write();
        };
        EXPECT_EQ(glbsketch::withExtras(file(c.had), 1, c.extras), file(c.has)) << c.had << " with " << c.extras;
    }

    GlbBuilder b;
    square(b);
    b.node("\"mesh\":0");
    b.node("");
    const Bytes on = glbsketch::withExtras(b.write(), 1, kind), off = glbsketch::withExtras(on, 1, "");
    EXPECT_EQ(off, b.write()) << "a node with nothing else";
    EXPECT_EQ(Scene::read(glbsketch::withExtras(on, 0, "\"a word\"")).objects()[0].extras, "\"a word\"");
}

TEST(ExtrasWrite, WhatCannotBeWrittenIsRefused)
{
    GlbBuilder b;
    square(b);
    b.node("\"mesh\":0");
    const Bytes file = b.write();
    for (const char* wrong : {"{", "}", "{]", "\"open", "\"open\\", "{} {}", "1 2", ",", "[1]]"})
        EXPECT_THROW((void)glbsketch::withExtras(file, 0, wrong), std::invalid_argument) << wrong;
    EXPECT_THROW((void)glbsketch::withExtras(file, 1, "{}"), std::invalid_argument) << "no such node";
    const auto why = [](const Bytes& glb, const Limits& limits = {}) -> std::optional<Reason> {
        try {
            (void)glbsketch::withExtras(glb, 0, "{}", limits);
        } catch (const SceneError& e) {
            return e.reason();
        }
        return std::nullopt;
    };
    Limits tight;
    tight.bytes = file.size();
    EXPECT_EQ(why(file, tight), Reason::TooLarge);
    EXPECT_EQ(why(Bytes(3)), Reason::NotGlb);
    EXPECT_EQ(why(Bytes(40)), Reason::NotGlb);
    Bytes old = file;
    old[4]    = std::byte{1};
    EXPECT_EQ(why(old), Reason::NotGlb);
    EXPECT_EQ(why(Bytes(file.begin(), file.begin() + 16)), Reason::Damaged);
    EXPECT_EQ(why(Bytes(file.begin(), file.begin() + 60)), Reason::Damaged);
}

TEST(SceneRead, TheSceneTheFileShowsIsTakenOrItsFirst)
{
    GlbBuilder b;
    const int  mesh = square(b);
    b.node(withMesh(mesh, "first"));
    b.node(withMesh(mesh, "second"), false);
    b.scenes = ",{\"nodes\":[1]}";
    b.shown  = "\"scene\":1,";
    EXPECT_EQ(namesOf(Scene::read(b.write())), std::vector<std::string>{"second"});
    b.shown = "";
    EXPECT_EQ(namesOf(Scene::read(b.write())), std::vector<std::string>{"first"});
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

    // Lines beside it are nothing to draw, so they are no object and the wrapping is still one.
    b.node(withMesh(b.mesh(0, ",\"mode\":1"), "guide lines"));
    EXPECT_EQ(namesOf(Scene::read(b.write())), (std::vector<std::string>{"table", "cup"}));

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

TEST(SceneRead, NumbersAreReadTheSameWhereACommaIsWritten)
{
    GlbBuilder b;
    b.node(withMesh(square(b), "wall", ",\"scale\":[1.5,1.5,1.5],\"translation\":[0.25,-2.5e-1,0]"));
    const std::string before = std::setlocale(LC_NUMERIC, nullptr);
    bool              comma  = false;
    for (const char* name : {"pl_PL.UTF-8", "de_DE.UTF-8", "Polish_Poland.1250", "German_Germany.1252"})
        comma = comma || (std::setlocale(LC_NUMERIC, name) && *std::localeconv()->decimal_point == ',');
    const auto box = Scene::read(b.write()).box();
    std::setlocale(LC_NUMERIC, before.c_str());
    if (!comma)
        GTEST_SKIP() << "this system has no locale with a comma";
    expectBox(box, {.25f, 0, -.25f, 1.75f, 0, 2.75f});
}

TEST(SceneRead, NamesAreAlwaysUtf8)
{
    const auto name = [](const std::string& json) {
        GlbBuilder b;
        b.node(withMesh(square(b), json));
        return Scene::read(b.write()).objects()[0].name;
    };
    const std::string none = "\xEF\xBF\xBD";
    EXPECT_EQ(name("\\ud83d\\ude00"), "\xF0\x9F\x98\x80") << "one character in two codes";
    EXPECT_EQ(name("\xF0\x9F\x98\x80 \xC5\x82 \xE2\x82\xAC"), "\xF0\x9F\x98\x80 \xC5\x82 \xE2\x82\xAC") << "as they are";
    EXPECT_EQ(name("a\\ud83d"), "a" + none);
    EXPECT_EQ(name("\\ud83d\\u0041"), none + "A") << "half a pair, then a letter";
    EXPECT_EQ(name("\\ude00b"), none + "b");
    EXPECT_EQ(name("ab\\u0000cd"), "ab" + none + "cd");
    EXPECT_EQ(name("a\\/b\\\\c\\\"d\\te"), "a/b\\c\"d\te");
    EXPECT_EQ(name("a\\\\u0041"), "a\\u0041") << "read once, not twice";
    EXPECT_EQ(name("a\xFF"), "a" + none);
    EXPECT_EQ(name("a\xE2\x82"), "a" + none + none) << "ends in the middle of one";
    EXPECT_EQ(name("\xC0\xAF"), none + none) << "longer than it needs";
    EXPECT_EQ(name("\xED\xA0\x80!"), none + "!") << "half a pair, as it stands";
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

    GlbBuilder bare; // a buffer is spoken of, and the file ends before any data
    bare.buffer       = "\"byteLength\":4";
    Bytes        file = bare.write();
    const auto   size = static_cast<std::uint32_t>(file.size() - 8); // the data's own heading is this long
    file.resize(size);
    std::memcpy(file.data() + 8, &size, sizeof size);
    EXPECT_EQ(refusal(file), Reason::Damaged);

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
    GlbBuilder below;
    below.node(withMesh(square(below), "wall", ",\"translation\":[-1e999,1e-999,0]"));
    EXPECT_EQ(refusal(below.write()), Reason::Damaged);
    GlbBuilder still; // too small to be told from nothing
    still.node(withMesh(square(still), "wall", ",\"translation\":[1e-999,0,0]"));
    EXPECT_EQ(refusal(still.write()), std::nullopt);
}

TEST(SceneRefuse, CornersCountedInAnythingButWholeNumbersAreRefused)
{
    const auto with = [](auto add) {
        GlbBuilder b;
        const int  points = b.points(k_square), indices = add(b);
        b.node(withMesh(b.mesh(points, ",\"indices\":" + std::to_string(indices)), "wall"));
        return refusal(b.write());
    };
    EXPECT_EQ(with([](GlbBuilder& b) { return b.add<std::int8_t>({0, 1, 2}, 5120, "SCALAR", 1); }), Reason::Damaged);
    EXPECT_EQ(with([](GlbBuilder& b) { return b.add<std::int16_t>({0, 1, 2}, b.k_short, "SCALAR", 1); }), Reason::Damaged);
    EXPECT_EQ(with([](GlbBuilder& b) { return b.add<float>({0, 1, 2}, b.k_float, "SCALAR", 1); }), Reason::Damaged);
}

TEST(SceneRefuse, NodesThatFormNoTreeAreRefused)
{
    GlbBuilder twice;
    twice.node(withMesh(square(twice), "a"));
    twice.roots += "0,";
    EXPECT_EQ(refusal(twice.write()), Reason::Damaged);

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

TEST(SceneRefuse, WhatIsTooLargeIsToldWithItsSizeAndTheLimit)
{
    const auto told = [](const Bytes& file, const Limits& limits) -> std::string {
        try {
            static_cast<void>(Scene::read(file, limits));
        } catch (const SceneError& e) {
            return e.what();
        }
        return {};
    };
    GlbBuilder b;
    const int  mesh = square(b); // two triangles
    for (int i = 0; i < 617; ++i)
        b.node(withMesh(mesh, "a"));
    const Bytes file = b.write();
    Limits      limits;
    limits.triangles = 999;
    EXPECT_EQ(told(file, limits), "The scene has 1,234 triangles; the limit is 999.") << "all there are, not as many as were read";
    limits       = {};
    limits.parts = 616;
    EXPECT_EQ(told(file, limits), "The scene has more than 616 parts, the limit.");
    limits       = {};
    limits.bytes = file.size() - 1;
    EXPECT_EQ(told(file, limits), "The file is 1 MB; the limit is 0 MB.");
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

    // Every `{}` of a list costs far more than its three bytes.
    for (int i = 0; i < 10'000; ++i)
        b.more += i == 0 ? ",\"materials\":[{}" : ",{}";
    b.more += "]";
    limits        = {};
    limits.memory = std::size_t{64} << 20;
    EXPECT_EQ(refusal(b.write(), limits), std::nullopt);
    for (const std::size_t kilobytes : {0, 1, 100, 1000, 5000}) {
        limits.memory = kilobytes << 10;
        EXPECT_EQ(refusal(b.write(), limits), Reason::TooLarge) << kilobytes;
    }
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
    const auto write = [](const Bytes& to) {
        try {
            for (const std::size_t node : {0, 2})
                EXPECT_GE(glbsketch::withExtras(to, node, "{\"kind\":\"character\"}").size(), to.size());
        } catch (const SceneError&) {
        } catch (const std::invalid_argument&) {
        }
    };
    for (std::size_t n = 0; n < file.size(); ++n)
        write(Bytes(file.begin(), file.begin() + static_cast<std::ptrdiff_t>(n)));
    for (std::size_t n = 0; n < file.size(); ++n)
        EXPECT_NE(refusal(Bytes(file.begin(), file.begin() + static_cast<std::ptrdiff_t>(n))), std::nullopt) << "cut at " << n;
    for (std::size_t n = 0; n < file.size(); ++n)
        for (const int to : {0x00, 0x01, 0x20, 0x22, 0x2D, 0x30, 0x39, 0x5D, 0x7D, 0x7F, 0x80, 0xFF}) {
            Bytes changed = file;
            changed[n]    = static_cast<std::byte>(to);
            (void)refusal(changed);
            write(changed);
        }
}
