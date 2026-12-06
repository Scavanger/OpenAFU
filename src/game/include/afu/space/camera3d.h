// SPDX-License-Identifier: GPL-3.0-or-later
// The 3D library's camera (0xb94d0..0xb9720) and its direction/angle helpers (0xb77d0, 0xb79a8,
// 0xb7bf0), with the runtime's asin/acos (0xc7c46, 0xc7c7e) as the game's x87 code computes them.
#pragma once
#include <cstdint>

#include "afu/space/mem.h"

namespace afu::space {

// 0xc7c46 / 0xc7c7e (on the x87 stack): atan2(x, sqrt(1 − x²)) and π/2 minus that.
double runtime_asin(double x);
double runtime_acos(double x);

// 0xb7bf0: a matrix from a direction and an up vector (all in memory: 3, 3 and 9 floats).
void basis_from(Mem& m, std::uint32_t direction, std::uint32_t up, std::uint32_t out);
// 0xb77d0: a matrix looking along a vector.
void look_along(Mem& m, std::uint32_t vector, std::uint32_t out);
// 0xb79a8: a matrix's three angles (1/0x4000 turns).
void angles_of(Mem& m, std::uint32_t matrix, std::uint32_t a, std::uint32_t b, std::uint32_t c);
// 0xb94d8: the camera angles (each & 0x3fff) without its matrix; 0xb96f8 with it.
void set_camera_angles(Mem& m, std::uint32_t a0, std::uint32_t a1, std::uint32_t a2, bool matrix);
// 0xb96b0: the camera position from a point (y and z swapped, the second negated).
void set_camera_position(Mem& m, std::uint32_t point);

}  // namespace afu::space
