/**
 * \file src/json_values.hpp
 * \brief Numbers and names of a JSON text, read the same on every computer.
 *
 * SPDX-License-Identifier: MIT
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#ifndef GLBSKETCH_JSON_VALUES_HPP
#define GLBSKETCH_JSON_VALUES_HPP

#ifdef __cplusplus

#include <string>
#include <string_view>

namespace glbsketch {

/**
 * \brief What is between the quotes of a JSON string, as UTF-8.
 *
 * Whatever is no character (half of a surrogate pair, bytes that are no UTF-8, a zero) becomes U+FFFD: the result is always
 * UTF-8, and has no zero in it.
 */
[[nodiscard]] std::string jsonText(std::string_view raw);

} // namespace glbsketch

extern "C" {
#endif

/// The number \p text begins with, 0 when with none. For cgltf, in place of atof(): that one takes the decimal mark from
/// the program's locale, and reads 1.5 as 1 where a comma is written.
double glbsketch_number(const char* text);

#ifdef __cplusplus
}
#endif

#endif /* GLBSKETCH_JSON_VALUES_HPP */
