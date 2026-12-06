// SPDX-License-Identifier: GPL-3.0-or-later
// Ship flight (space/flight.cpp and around).
#pragma once
#include <cstdint>

#include "afu/space/mem.h"

namespace afu::space {

// 0x8dd84: the ship's top speed now (+0x1a8 = +0x1ac × how well its engines work), from the
// systems of its engineering record ([+0x564] +0x20) and its power ([+0x564] +0x6c, +0x88).
void engine_speed(Mem& m, std::uint32_t ship);

}  // namespace afu::space
