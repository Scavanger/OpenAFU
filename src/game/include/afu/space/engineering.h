// SPDX-License-Identifier: GPL-3.0-or-later
// Ship engineering in combat (engineer/*.cpp): the engineering record ([ship+0x564]) and its
// systems (+0x20, +0x24 of them, 0x9c bytes each).
#pragma once
#include <cstdint>

#include "afu/space/mem.h"
#include "afu/space/pipeline.h"

namespace afu::space {

// 0x73452: one system's power for this frame. The power it gets (+0x64) moves one step towards
// what is asked (+0x94) within its level (+0x60) and maximum (+0x70) — at once for ships not the
// player's; while it draws power, every 0x123 ticks (+0x5c) the reserves (record +0x90, +0x5c,
// +0x78 in that order) and its level pay (ticks since / 291.3 + 1.5, at most 5); the gauges
// (+0x8c, +0x88) get percentages; the record totals (+0xbc, +0xb8) add what it gets.
void system_power(Mem& m, std::uint32_t record, std::uint32_t system);

// 0x74703 / 0x74653: a gauge pair (`gauge`[0], [1]) follows a system's value (+0x34 into [0],
// +0x30 into [1]) as a percentage of +0x38; a reading less than one percent step away from the
// other one keeps one step of it.
void gauge_wanted(Mem& m, std::uint32_t system, std::uint32_t gauge);
void gauge_working(Mem& m, std::uint32_t system, std::uint32_t gauge);
// 0x73afc: a damaged system (level +0x60 at 0) under repair: its working part (+0x30) moves to
// what the crew want (+0x34, from +0x98 within +0x90), paid from the repair reserve (record
// +0x90) every +0x40 ticks; drained (timed, +0x4c / +0x48) in combat modes 7 and 9; gauges
// (+0x88) and the record totals (+0xb8 wanted − working, +0xbc working). An undamaged system
// only clears its gauge.
void system_repair(Mem& m, std::uint32_t record, std::uint32_t system);

// 0x7382e: a damaged kind-2 system: its working part (+0x30) moves to what the crew want; each
// step up takes one of the record's units (+0xa0) and 25 from a reserve (+0x90, +0x5c, +0x78:
// the first with 25), each step down returns a unit and 20 to +0x90. Gauge in tenths.
void system_units(Mem& m, std::uint32_t record, std::uint32_t system);
// 0x73f02: a damaged kind-5/6 system: its working part moves to what the crew want (+0x98, when
// set), up by the time since +0x58 over +0x40 (+1.5, at most 5) at a time, down one at a time.
void system_restore(Mem& m, std::uint32_t record, std::uint32_t system);

// 0x72df2: the ship's power plant for this frame. Two generators (systems 0x22 and 0x21; 0x13
// and 0x12 for ships not the player's) each give power (record +0x5c, +0x78) from their working
// part and condition (+0x78, in %) over the time since they last ran (at most 291.3 ticks, at
// least 145 apart); a generator run harder than its condition allows wears (with a warning,
// 7435b, on the player's ship), one run gently recovers. The reserve (record +0x90) gets half
// of it, up to what the reserve system (0x20 / 0x11) holds; that system shows it.
void power_plant(Mem& m, Fallback& fallback, std::uint32_t record);
// 0x7205a(e): the engineering screen's three power bars (available +0x60, in use +0x38 - +0x60,
// stored +0x64) with their numbers (sprintf 0xb0b03 into the original's frame at esp - 0x20), redrawn
// only when one changed (last values 0x164bd0..0x164bd8).
void power_bars(Mem& m, Fallback& fallback, std::uint32_t e, std::uint32_t esp);

// 0x727c6: a ship's engineering for this frame (every ship, every frame). Normally: the power
// plant (72df2), the engineer's decisions every 0x5af ticks (75adc for a computer engineer with
// +0x4c, else 75d5e), then every system by kind (2: units; 5, 6: restore; 0xd: power only;
// others: repair) and its power, with the totals at +0xdc..+0xe8; for the player's ship the hull
// warnings (75090/75383 voice) and, at no hull left, the end ([0x210ae8] = 0x1fe). With
// engineering paused in mode 9 ([0x210ae4]): the blinking panel and 7205a instead.
// `esp`: the original's stack pointer at entry.
void engineering_update(Mem& m, Fallback& fallback, std::uint32_t record, std::uint32_t esp);

}  // namespace afu::space
