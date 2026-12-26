/**
 * \file src/cgltf.c
 * \brief The one place cgltf is compiled in.
 *
 * SPDX-License-Identifier: MIT
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#include "json_values.hpp"

#define CGLTF_ATOF(text) glbsketch_number(text)
#define CGLTF_IMPLEMENTATION
#include "cgltf.h"
