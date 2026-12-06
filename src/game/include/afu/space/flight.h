// SPDX-License-Identifier: GPL-3.0-or-later
// Ship flight (space/flight.cpp and around).
#pragma once
#include <cstdint>

#include "afu/space/mem.h"

namespace afu::space {

// 0x8dd84: the ship's top speed now (+0x1a8 = +0x1ac × how well its engines work), from the
// systems of its engineering record ([+0x564] +0x20) and its power ([+0x564] +0x6c, +0x88).
void engine_speed(Mem& m, std::uint32_t ship);

// 0x8dbbf: a 3-sample history (+0 newest) gets a new sample: the mean of the old three and twice
// `push`, kept within ±limit (by the sign of push). Returns whether it moved by more than 20.
bool push_speed_sample(Mem& m, std::uint32_t samples, float limit, float push);
// 0x8dcb5: the engines' load from the ship's speed (+0x194 / +0x1ac).
void engine_load(Mem& m, std::uint32_t ship);
// 0x8e3f7: a turn (+0x18..+0x20) added to the ship's orientation (+0x24..+0x2c).
void apply_turn(Mem& m, std::uint32_t object);

}  // namespace afu::space
