// SPDX-License-Identifier: GPL-3.0-or-later
// The player's power levels (0x7a2cc / 0x7a560): five presets "level0.dat".."level4.dat" (a dword
// per system, read once into 0x210d64) set every system's power (+0x98 and +0x90 of each 0x9c-byte
// system of [0x1896a8]); level 4 is battle stations (shields to full once, 0x7a560).
#pragma once
#include <cstdint>

#include "afu/space/mem.h"
#include "afu/space/pipeline.h"

namespace afu::space {

// 0x7a2cc(level): the preset (0..4) applied and its panel light (items 0x23.. of the conn panel)
// lit. `esp`: the original's entry stack pointer (the file name is built in its frame).
void set_power_level(Mem& m, Fallback& fallback, std::uint32_t esp, std::int32_t level);
// 0x7a560: shields raised to full (the Raise Shields light, "Shields raised to 100%", the shield
// systems' charge), the battle-stations voice the first time.
void battle_stations(Mem& m, Fallback& fallback);

}  // namespace afu::space
