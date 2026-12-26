/**
 * \file src/json_values.cpp
 * \brief Numbers and names of a JSON text.
 *
 * SPDX-License-Identifier: MIT
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#include "json_values.hpp"

#include <charconv>
#include <cstdint>
#include <cstring>
#include <limits>
#include <optional>

namespace glbsketch {

namespace {

constexpr char32_t k_noCharacter  = 0xFFFD;
constexpr char32_t k_lastOfAll    = 0x10FFFF;
constexpr char32_t k_highFirst = 0xD800, k_lowFirst = 0xDC00, k_lowLast = 0xDFFF; //!< Halves of a pair.

void append(std::string& out, char32_t c)
{
    if (c == 0 || c > k_lastOfAll || (c >= k_highFirst && c <= k_lowLast))
        c = k_noCharacter;
    const auto rest = [&](int shift) { out += static_cast<char>(0x80 | (c >> shift & 0x3F)); };
    if (c < 0x80) {
        out += static_cast<char>(c);
    } else if (c < 0x800) {
        out += static_cast<char>(0xC0 | c >> 6);
        rest(0);
    } else if (c < 0x10000) {
        out += static_cast<char>(0xE0 | c >> 12);
        rest(6);
        rest(0);
    } else {
        out += static_cast<char>(0xF0 | c >> 18);
        rest(12);
        rest(6);
        rest(0);
    }
}

/// Takes one character written as UTF-8 off \p raw; one byte of what is none.
char32_t takeCharacter(std::string_view& raw)
{
    const auto  at    = [&](std::size_t i) { return static_cast<char32_t>(static_cast<unsigned char>(raw[i])); };
    const auto  first = at(0);
    std::size_t size  = first < 0x80 ? 1 : first >> 5 == 0x6 ? 2 : first >> 4 == 0xE ? 3 : first >> 3 == 0x1E ? 4 : 0;
    // What a character of so many bytes is at the least: one written longer than it needs is no UTF-8.
    constexpr char32_t k_least[] = {0, 0, 0x80, 0x800, 0x10000};
    char32_t           c         = size == 1 ? first : size == 0 ? k_noCharacter : first & (0x7Fu >> size);
    for (std::size_t i = 1; i < size; ++i) {
        if (i >= raw.size() || at(i) >> 6 != 0x2) {
            size = 0;
            break;
        }
        c = c << 6 | (at(i) & 0x3F);
    }
    if (size == 0 || c < k_least[size]) {
        raw.remove_prefix(1);
        return k_noCharacter;
    }
    raw.remove_prefix(size);
    return c;
}

/// Takes the four digits after `\u` off \p raw.
std::optional<char32_t> takeCode(std::string_view& raw)
{
    constexpr std::size_t k_digits = 4;
    std::uint32_t         code     = 0;
    if (raw.size() < k_digits || std::from_chars(raw.data(), raw.data() + k_digits, code, 16).ptr != raw.data() + k_digits)
        return std::nullopt;
    raw.remove_prefix(k_digits);
    return code;
}

} // namespace

std::string jsonText(std::string_view raw)
{
    std::string out;
    while (!raw.empty()) {
        if (raw[0] != '\\') {
            append(out, takeCharacter(raw));
            continue;
        }
        raw.remove_prefix(1);
        const char mark = raw.empty() ? '\0' : raw[0];
        raw.remove_prefix(raw.empty() ? 0 : 1);
        if (mark != 'u') {
            constexpr std::string_view k_marks = "\"\\/bfnrt", k_meant = "\"\\/\b\f\n\r\t";
            const auto                 which = k_marks.find(mark);
            append(out, which == k_marks.npos ? k_noCharacter : static_cast<char32_t>(k_meant[which]));
            continue;
        }
        auto code = takeCode(raw);
        if (code && *code >= k_highFirst && *code < k_lowFirst && raw.starts_with("\\u")) { // a character of two codes
            std::string_view after = raw.substr(2);
            if (const auto low = takeCode(after); low && *low >= k_lowFirst && *low <= k_lowLast) {
                code = 0x10000 + ((*code - k_highFirst) << 10) + (*low - k_lowFirst);
                raw  = after;
            }
        }
        append(out, code.value_or(k_noCharacter));
    }
    return out;
}

} // namespace glbsketch

double glbsketch_number(const char* text)
{
    double      value = 0;
    const char* end   = text + std::strlen(text);
    if (std::from_chars(text, end, value).ec != std::errc::result_out_of_range)
        return value;
    // Too small to tell from nothing, or too large for any number: it does not say which.
    if (std::strpbrk(text, "eE") && std::strstr(std::strpbrk(text, "eE"), "-"))
        return 0;
    return *text == '-' ? -std::numeric_limits<double>::infinity() : std::numeric_limits<double>::infinity();
}
