/**
 * \file tools/glbsketch.cpp
 * \brief Draws a scene into a PNG, or tells what is in it.
 *
 * SPDX-License-Identifier: MIT
 *
 * \author ShadobaDev <shadobadev@gmail.com>
 * \date 2026-12-25
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#include <glbsketch/drawing.hpp>
#include <glbsketch/scene.hpp>
#include <glbsketch/shot.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace glbsketch;

constexpr const char* k_help = R"(glbsketch: draws a 3D scene from a camera as a sketch.

  glbsketch SCENE.glb                  tells what is in the scene
  glbsketch SCENE.glb OUT.png [...]    draws it

Where from:
  --start whole|eye|low|above|close    a shot to begin from (eye); --subject NAME: of what
  --at X,Y,Z  --yaw D  --pitch D  --roll D
  --lens straight|panorama|fisheye     --width D: what it takes in, in degrees
  --verticals                          walls stay upright however the camera looks
What of it:
  --show NAME@VERSION   --hide NAME    each as often as needed
  --sun YAW,HEIGHT  --no-sun  --light NAME (a thing that shines, as often as needed)  --no-shade  --occlusion PERCENT (0)
  --grid  --grid-every METRES (0.5)
How:
  --size WxH (1600x900)  --fineness N (2)  --line PIXELS (1.5)  --threads N
)";

/// The words after the two files: `--name value`, or `--name` alone.
class Options {
public:
    Options(int count, char** words)
    {
        static const std::vector<std::string_view> k_alone{"--verticals", "--no-sun", "--no-shade", "--grid"};
        for (int i = 0; i < count; ++i) {
            const std::string name = words[i];
            if (std::ranges::find(k_alone, name) != k_alone.end())
                m_said[name];
            else if (name.starts_with("--") && i + 1 < count)
                m_said[name].push_back(words[++i]);
            else
                throw std::invalid_argument("not understood: " + name);
        }
    }

    /// The values given for \p name; it is known then.
    [[nodiscard]] std::vector<std::string> all(const std::string& name)
    {
        const auto               it  = m_said.find(name);
        std::vector<std::string> out = it == m_said.end() ? std::vector<std::string>{} : it->second;
        if (it != m_said.end())
            m_said.erase(it);
        return out;
    }
    [[nodiscard]] bool has(const std::string& name) { return m_said.erase(name) > 0; }
    /// Numbers with \p mark between them, into \p into.
    template <class... T>
    void numbers(const std::string& name, char mark, T&... into)
    {
        for (const std::string& value : all(name)) {
            const char *at = value.data(), *end = at + value.size();
            std::size_t left = sizeof...(into);
            const auto  one  = [&](auto& number) {
                const auto [to, error] = std::from_chars(at, end, number);
                if (error != std::errc() || (--left > 0 ? to == end || *to != mark : to != end))
                    throw std::invalid_argument("not understood: " + name + " " + value);
                at = to + (left > 0 ? 1 : 0);
            };
            (one(into), ...);
        }
    }
    template <class T>
    [[nodiscard]] T choice(const std::string& name, const std::map<std::string, T>& choices, T otherwise)
    {
        for (const std::string& value : all(name)) {
            const auto it = choices.find(value);
            if (it == choices.end())
                throw std::invalid_argument("not understood: " + name + " " + value);
            otherwise = it->second;
        }
        return otherwise;
    }
    void nothingLeft() const
    {
        if (!m_said.empty())
            throw std::invalid_argument("not understood: " + m_said.begin()->first);
    }

private:
    std::map<std::string, std::vector<std::string>> m_said;
};

/// Writes an RGB picture as a PNG. Its data is stored, not packed: a few megabytes, and no library for it.
class Png {
public:
    static std::string of(int width, int height, const std::string& rgb)
    {
        std::string rows;
        const auto  wide = static_cast<std::size_t>(width) * 3;
        for (std::size_t y = 0; y < static_cast<std::size_t>(height); ++y)
            rows += std::string(1, 0) + rgb.substr(y * wide, wide); // each row begins with how it is coded: as it is
        constexpr std::size_t k_block = 65535;
        std::string           packed  = "\x78\x01";
        for (std::size_t at = 0; at < rows.size(); at += k_block) {
            const std::string part = rows.substr(at, k_block);
            const auto        size = static_cast<std::uint32_t>(part.size());
            packed += static_cast<char>(at + k_block >= rows.size());
            for (const std::uint32_t v : {size & 0xFF, size >> 8, ~size & 0xFF, (~size >> 8) & 0xFF})
                packed += static_cast<char>(v);
            packed += part;
        }
        std::uint32_t a = 1, b = 0;
        for (const char c : rows) {
            a = (a + static_cast<unsigned char>(c)) % 65521;
            b = (b + a) % 65521;
        }
        packed += number(b << 16 | a);
        return "\x89PNG\r\n\x1A\n" + chunk("IHDR", number(static_cast<std::uint32_t>(width)) + number(static_cast<std::uint32_t>(height)) + std::string("\x08\x02\0\0\0", 5))
             + chunk("IDAT", packed) + chunk("IEND", "");
    }

private:
    static std::string number(std::uint32_t v)
    {
        return {static_cast<char>(v >> 24), static_cast<char>(v >> 16), static_cast<char>(v >> 8), static_cast<char>(v)};
    }
    static std::string chunk(const std::string& name, const std::string& data)
    {
        std::uint32_t crc = 0xFFFFFFFF;
        for (const char c : name + data) {
            crc ^= static_cast<unsigned char>(c);
            for (int i = 0; i < 8; ++i)
                crc = crc & 1 ? crc >> 1 ^ 0xEDB88320 : crc >> 1;
        }
        return number(static_cast<std::uint32_t>(data.size())) + name + data + number(~crc);
    }
};

std::string coloured(const Drawing& d, float occlusion)
{
    using Colour = std::array<float, 3>;
    constexpr Colour k_paper{255, 255, 255}, k_shade{208, 209, 222}, k_shut{88, 91, 124}, k_grid{90, 165, 240}, k_ink{25, 27, 40};
    constexpr float  k_most = 255, k_gridStrength = 0.45f, k_inkStrength = 0.82f;
    std::string      out(d.ink.size() * 3, 0);
    for (std::size_t i = 0; i < d.ink.size(); ++i)
        for (std::size_t c = 0; c < 3; ++c) {
            float      v    = k_paper[c];
            const auto over = [&](const std::vector<std::uint8_t>& part, float colour, float strength) {
                if (!part.empty())
                    v += (colour - v) * static_cast<float>(part[i]) / k_most * strength;
            };
            over(d.shade, k_shade[c], 1);
            over(d.occlusion, k_shut[c], occlusion);
            over(d.grid, k_grid[c], k_gridStrength);
            over(d.ink, k_ink[c], k_inkStrength);
            out[i * 3 + c] = static_cast<char>(static_cast<std::uint8_t>(v));
        }
    return out;
}

void tell(const Scene& scene)
{
    std::cout << scene.triangleCount() << " triangles, " << scene.objects().size() << " objects:\n";
    for (const Object& o : scene.objects()) {
        const auto size = [](float low, float high) { return static_cast<float>(static_cast<int>((high - low) * 100 + 0.5f)) / 100; };
        std::cout << "  " << o.name << (o.version.empty() ? "" : "@" + o.version) << "   " << size(o.box.low.x, o.box.high.x) << " x "
                  << size(o.box.low.y, o.box.high.y) << " x " << size(o.box.low.z, o.box.high.z) << " m\n";
    }
}

int run(int count, char** words)
{
    std::ifstream file(std::filesystem::path(words[1]), std::ios::binary);
    if (!file)
        throw std::runtime_error(std::string("cannot open ") + words[1]);
    const std::vector<char> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    const Scene             scene = Scene::read(std::as_bytes(std::span(bytes)));
    if (count == 2) {
        tell(scene);
        return 0;
    }

    Options     said(count - 3, words + 3);
    DrawOptions how;
    said.numbers("--size", 'x', how.width, how.height);
    said.numbers("--fineness", ',', how.fineness);
    said.numbers("--line", ',', how.line);
    said.numbers("--threads", ',', how.threads);
    how.shade = !said.has("--no-shade");
    how.grid  = said.has("--grid");
    constexpr float k_most    = 100;
    float           occlusion = 0;
    said.numbers("--occlusion", ',', occlusion);
    how.occlusion = occlusion > 0;
    said.numbers("--grid-every", ',', how.gridEvery);

    Shot shot;
    for (const std::string& name : said.all("--hide"))
        shot.hidden.push_back(name);
    for (const std::string& name : said.all("--show")) {
        const auto at = name.find('@');
        shot.versions.push_back({name.substr(0, at), at == name.npos ? std::string() : name.substr(at + 1)});
    }
    const auto subject = said.all("--subject");
    shot = startingShot(scene, said.choice<Start>("--start", {{"whole", Start::Whole}, {"eye", Start::EyeLevel}, {"low", Start::Low}, {"above", Start::Above}, {"close", Start::Close}}, Start::EyeLevel),
                        static_cast<float>(how.width) / static_cast<float>(how.height), shot, subject.empty() ? std::string() : subject.back());
    Camera& camera = shot.camera;
    said.numbers("--at", ',', camera.at.x, camera.at.y, camera.at.z);
    said.numbers("--yaw", ',', camera.yaw);
    said.numbers("--pitch", ',', camera.pitch);
    said.numbers("--roll", ',', camera.roll);
    said.numbers("--width", ',', camera.width);
    camera.lens          = said.choice<Lens>("--lens", {{"straight", Lens::Straight}, {"panorama", Lens::Panorama}, {"fisheye", Lens::Fisheye}}, camera.lens);
    camera.keepVerticals = said.has("--verticals");
    said.numbers("--sun", ',', shot.light.sunYaw, shot.light.sunHeight);
    shot.light.sun     = !said.has("--no-sun");
    shot.light.sources = said.all("--light");
    said.nothingLeft();
    for (const std::string& name : missingNames(scene, shot))
        std::cerr << "Not in the scene: " << name << '\n';

    const auto    begun = std::chrono::steady_clock::now();
    const Drawing drawn = *draw(scene, shot, how);
    const auto    took  = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begun).count();
    std::ofstream out(std::filesystem::path(words[2]), std::ios::binary);
    out << Png::of(drawn.width, drawn.height, coloured(drawn, occlusion / k_most));
    if (!out.flush())
        throw std::runtime_error(std::string("cannot write ") + words[2]);
    std::cout << words[2] << ": " << took << " ms, from " << camera.at.x << ',' << camera.at.y << ',' << camera.at.z << " yaw " << camera.yaw
              << " pitch " << camera.pitch << '\n';
    return 0;
}

} // namespace

int main(int count, char** words)
{
    if (count < 2 || std::string_view(words[1]) == "--help") {
        std::cout << k_help;
        return count < 2 ? 2 : 0;
    }
    try {
        return run(count, words);
    } catch (const std::exception& e) {
        std::cerr << "glbsketch: " << e.what() << '\n';
        return 1;
    }
}
