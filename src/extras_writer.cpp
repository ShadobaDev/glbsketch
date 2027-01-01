/**
 * \file src/extras_writer.cpp
 * \brief Writes a node's extras into a GLB, and leaves all else in it as it is.
 *
 * SPDX-License-Identifier: MIT
 *
 * \author ShadobaDev <shadobadev@gmail.com>
 * \date 2026-12-30
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#include <glbsketch/scene.hpp>

#include "glb_reader.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>
#include <optional>
#include <string>
#include <string_view>

namespace glbsketch {

namespace {

using Reason = SceneError::Reason;

// A GLB: its mark, its version and its length; then chunks, each with its length and its kind, the JSON first.
constexpr std::uint32_t k_glb = 0x46546C67, k_version = 2, k_json = 0x4E4F534A;
constexpr std::size_t   k_number = sizeof(std::uint32_t), k_heading = 3 * k_number, k_chunkHeading = 2 * k_number;
constexpr std::size_t   k_lengthAt = 2 * k_number;

constexpr std::string_view k_blank = " \t\r\n";

[[nodiscard]] std::uint32_t numberAt(std::span<const std::byte> glb, std::size_t at)
{
    std::uint32_t n = 0;
    std::memcpy(&n, glb.data() + at, sizeof n);
    return n;
}

void put(std::vector<std::byte>& out, std::size_t number)
{
    const auto n = static_cast<std::uint32_t>(number);
    out.insert(out.end(), reinterpret_cast<const std::byte*>(&n), reinterpret_cast<const std::byte*>(&n) + sizeof n);
}

/// The length of the JSON in \p glb, all of it known to be there.
[[nodiscard]] std::size_t jsonLength(std::span<const std::byte> glb)
{
    if (glb.size() < k_number || numberAt(glb, 0) != k_glb)
        throw SceneError(Reason::NotGlb, "This is not a GLB 2.0 file.");
    if (glb.size() < k_heading + k_chunkHeading)
        throw SceneError(Reason::Damaged, "The file is damaged: it ends too early.");
    if (numberAt(glb, k_number) != k_version)
        throw SceneError(Reason::NotGlb, "This is not a GLB 2.0 file.");
    const std::size_t length = numberAt(glb, k_heading);
    if (numberAt(glb, k_heading + k_number) != k_json || length > glb.size() - k_heading - k_chunkHeading)
        throw SceneError(Reason::Damaged, "The file is damaged: it ends too early.");
    return length;
}

/// Goes over a JSON text without taking it apart: where its values begin and end. Nothing in it is trusted, and nothing recurs.
class Walker {
public:
    /// A member of an object: where its name begins, and where its value does and ends.
    struct Member {
        std::size_t name = 0, value = 0, end = 0;
    };

    explicit Walker(std::string_view text) : m_text(text) {}

    /// The first place from \p at on that is not blank; the text's end when there is none.
    [[nodiscard]] std::size_t past(std::size_t at) const { return std::min(m_text.find_first_not_of(k_blank, at), m_text.size()); }

    [[nodiscard]] bool is(std::size_t at, char c) const { return at < m_text.size() && m_text[at] == c; }

    /// Where the value that begins at \p at ends, or nothing when it does not.
    [[nodiscard]] std::optional<std::size_t> endOf(std::size_t at) const
    {
        std::string open; // the brackets to be closed yet
        for (std::size_t i = at; i < m_text.size(); ++i) {
            const char c = m_text[i];
            if (c == '"') {
                for (++i; i < m_text.size() && m_text[i] != '"'; ++i)
                    if (m_text[i] == '\\')
                        ++i;
                if (i >= m_text.size())
                    return std::nullopt;
            } else if (c == '{' || c == '[') {
                open += c == '{' ? '}' : ']';
                continue;
            } else if (c == '}' || c == ']') {
                if (open.empty() || open.back() != c)
                    return std::nullopt;
                open.pop_back();
            } else if (open.empty()) { // a number or a word
                const std::size_t end = std::min(m_text.find_first_of(" \t\r\n,]}{[\":", i), m_text.size());
                return end > at ? std::optional(end) : std::nullopt;
            }
            if (open.empty())
                return i + 1;
        }
        return std::nullopt;
    }

    /// The member \p name of the object at \p at, the first of it; \p before is where the one before it ends. A damaged object throws.
    [[nodiscard]] std::optional<Member> member(std::size_t at, std::string_view name, std::size_t* before = nullptr) const
    {
        need(is(at, '{'));
        std::size_t last = 0;
        for (std::size_t i = past(at + 1); !is(i, '}'); i = past(i + 1)) {
            need(is(i, '"'));
            Member            m{i};
            const std::size_t said = need(endOf(i)), colon = past(said);
            need(is(colon, ':'));
            m.value = past(colon + 1);
            m.end   = need(endOf(m.value));
            if (m_text.substr(i + 1, said - i - 2) == name) {
                if (before)
                    *before = last;
                return m;
            }
            last = m.end;
            i    = past(m.end);
            if (is(i, '}'))
                break;
            need(is(i, ','));
        }
        return std::nullopt;
    }

    /// Where item \p number of the list at \p at begins, or nothing when it has fewer. A damaged list throws.
    [[nodiscard]] std::optional<std::size_t> item(std::size_t at, std::size_t number) const
    {
        need(is(at, '['));
        for (std::size_t i = past(at + 1); !is(i, ']'); i = past(i + 1)) {
            const std::size_t end = need(endOf(i));
            if (number-- == 0)
                return i;
            i = past(end);
            if (is(i, ']'))
                break;
            need(is(i, ','));
        }
        return std::nullopt;
    }

private:
    static void need(bool sound)
    {
        if (!sound)
            throw SceneError(Reason::Damaged, "The file is damaged: its description cannot be read.");
    }
    static std::size_t need(std::optional<std::size_t> found)
    {
        need(found.has_value());
        return *found;
    }

    std::string_view m_text;
};

} // namespace

std::vector<std::byte> withExtras(std::span<const std::byte> glb, std::size_t node, std::string_view extras, const Limits& limits)
{
    const Walker      told(extras);
    const std::size_t begins = told.past(0);
    const bool        none   = begins == extras.size();
    if (const auto ends = told.endOf(begins); !none && (!ends || told.past(*ends) != extras.size()))
        throw std::invalid_argument("glbsketch: the extras are no JSON value");

    const std::size_t length = jsonLength(glb), after = k_heading + k_chunkHeading + length;
    std::string       json(reinterpret_cast<const char*>(glb.data()) + k_heading + k_chunkHeading, length);
    const Walker      file(json);
    const auto        nodes = file.member(file.past(0), "nodes");
    const auto        at    = nodes ? file.item(nodes->value, node) : std::nullopt;
    if (!at)
        throw std::invalid_argument("glbsketch: the file has no such node");

    std::size_t before = 0;
    const auto  had    = file.member(*at, "extras", &before);
    if (had && !none) {
        json.replace(had->value, had->end - had->value, extras);
    } else if (had) { // gone with the comma after it, or as the last one with that before it
        const std::size_t next = file.past(had->end);
        const bool        last = !file.is(next, ',');
        const std::size_t from = last && before > 0 ? before : had->name;
        json.erase(from, (last ? had->end : next + 1) - from);
    } else if (!none) {
        json.insert(*at + 1, "\"extras\":" + std::string(extras) + (file.is(file.past(*at + 1), '}') ? "" : ","));
    }

    json.erase(json.find_last_not_of(' ') + 1); // what fills it up to whole numbers
    json.resize((json.size() + k_number - 1) / k_number * k_number, ' ');
    const std::size_t size = k_heading + k_chunkHeading + json.size() + (glb.size() - after);
    if (const auto most = std::min<std::size_t>(limits.bytes, std::numeric_limits<std::uint32_t>::max()); size > most)
        tooLarge(size, most);
    std::vector<std::byte> out(glb.begin(), glb.begin() + k_lengthAt);
    out.reserve(size);
    put(out, size);
    put(out, json.size());
    put(out, k_json);
    out.insert(out.end(), reinterpret_cast<const std::byte*>(json.data()), reinterpret_cast<const std::byte*>(json.data()) + json.size());
    out.insert(out.end(), glb.begin() + static_cast<std::ptrdiff_t>(after), glb.end());
    return out;
}

} // namespace glbsketch
