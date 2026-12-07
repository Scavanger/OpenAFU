// SPDX-License-Identifier: GPL-3.0-or-later
// Leaving a battle at warp (space/flight.cpp 0x8e8c1, 0x8ef28).
#pragma once

#include <cstdint>

#include "afu/space/mem.h"
#include "afu/space/pipeline.h"

namespace afu::space {

// 0x8e8c1(ship): the ship goes to warp, away from the battle: refused (the Enterprise says why: voices
// 0x81 / 0x82 and the log) with the ship destroyed or crippled (+0x2a bit 4), its reactors or drives
// under 25%, or a warp engine under 200; else a warp film, the viewer going to warp (cheap.pic and
// three sprites for 0x369), and the ship (reactors·300 + drives·100 + engines·30)·5/4 further along
// its heading, its engines' power spent, the encounter over (0x167f8c = -1), the alert off when
// every other ship is 110000 away. `esp`: the original's entry esp.
void warp_out(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t esp);
// 0x8ef28(ship): the Enterprise leaves combat on an autowarp (to the nearer of two places, 0x4f7ec),
// refused at red alert or with its engines under 75% / 50% / 750; combat ends with 0x104.
void autowarp_out(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t esp);
// 0x4f7ec(code): the autowarp's place (0x210344: sector, system, planet, kind, index) from table
// 0x159f38.
void set_autowarp_place(Mem& m, std::int32_t code);

}  // namespace afu::space
