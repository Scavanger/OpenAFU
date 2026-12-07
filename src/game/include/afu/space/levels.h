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

// 0x6b9c3(slider): Delegate on / off ([0x1896a4]+0x75): on, the computer flies the player's ship
// (+0x554) and, with an enemy about, battle stations, weapons lock (0x794a0), full weapon power,
// the script restarted when it waits (0x7d55e) and power level 4; off, its orders cleared. The
// slider (0x6b8c6) shows the state.
void toggle_delegate(Mem& m, Fallback& fallback, std::uint32_t slider, std::uint32_t esp);
// 0x6b8c6(slider): the slider's two pictures by the Delegate state, redrawn on the conn panel.
void delegate_slider(Mem& m, std::uint32_t slider);
// 0x794a0: Weapons Lock toggled (0x794f3).
void toggle_weapons_lock(Mem& m, Fallback& fallback, std::uint32_t esp);

// 0x6d13c / 0x6d1b4: the five weapon buttons ([0x1896a0] + 0x38 + 16·i) off (greyed, their press
// handler 0x79e7c) / on.
void weapon_buttons_off(Mem& m);
void weapon_buttons_on(Mem& m);
// 0x826a4: the six panel buttons ([0x1896a4] + 0x18 + 16·i) reset.
void reset_panel_buttons(Mem& m);
// 0x92b4e: the message logs (0x2184 bytes at [0x211370]).
void new_message_logs(Mem& m, Fallback& fallback);
// 0x6f1f1(system): its level in percent of its maximum (+0x30 / +0x38 · [0xf8163], chopped).
std::int32_t system_percent(Mem& m, std::uint32_t system);
// 0x6f508(engineering, 0 = the player's): the highest of the three shield systems' percents.
std::int32_t shields_percent(Mem& m, std::uint32_t eng);

// 0x6ed42(ship (0: [0x1896a8]), kind (1..0xd, or 0x100e every system), mode): the ship's systems of
// that kind (35 of 0x9c bytes at [ship+0x20], kind at +0x20) set: mode & 0xf00: level (+0x60) = mode's
// low byte; else 1 off, 2 the normal level (+0x70), 3 up and 4 down by three times it ([0xf8046],
// [0xf804a]); the timer +0x30 cleared. Another kind: a MonoPrint.
void set_system_levels(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t kind, std::uint32_t mode);

}  // namespace afu::space
