// SPDX-License-Identifier: GPL-3.0-or-later
// Ship tactics in combat (engineer/ai.cpp and around).
#pragma once
#include <cstdint>

#include "afu/space/mem.h"
#include "afu/space/pipeline.h"

namespace afu::space {

// 0x77324: a ship's tactics for this frame (every ship but kind 6). Without a live target (or in
// mode 0x43) only its tactics script (+0x550, 7d458) runs every 0x12 ticks. Otherwise, when its
// tactics time (+0x7d0) has come: the player's ship picks a better target; every 0x5af ticks
// (+0x7b8) it fires when nearer than 6500 (8743d) and, with the target ahead or behind, turns its
// weapons (85e1a) — the player's ship also sets the weapon spread display; by distance it
// closes in (course to the target, speed 1000) or hangs back (7865d / 785e7); every 0x5af ticks
// (+0x7b4) it decides: flee from a much stronger target, retreat (7831d), nuke (78137), follow
// its script, or close in (speed 700 beyond 15000). Not native yet (fallback): the steps named.
void ship_tactics(Mem& m, Fallback& fallback, std::uint32_t ship);

// System health in %: working / whole over a group of systems (0x6fb43 0..7, 0x6fc4f 32..34,
// 0x6fce9 13..18, 0x6fdcb 27..31; enemies: 0x6f8d1 0..5, 0x6f99f 17..19, 0x6fa2b 8..11,
// 0x6facf 15..16); `factor` is the constant's address (100.0). No record: the player's.
std::int32_t system_health(Mem& m, std::uint32_t record, std::uint32_t first, std::uint32_t count, std::uint32_t factor);
// 0x76705: the crew's wish (+0x98) of each system in a list (ended by 0x23) cut by `rate`.
void cut_wishes(Mem& m, std::uint32_t systems, std::uint32_t list, float rate);
// 0x76794: ... set to `rate` × whole (+0x38), at least the limit (+0x90).
void wish_share(Mem& m, std::uint32_t systems, std::uint32_t list, float rate);
// 0x76827: ... set to the working part (+0x30), at least the limit.
void wish_working(Mem& m, std::uint32_t systems, std::uint32_t list);
// 0x762b2..0x766dd: the engineer's 11 power strategies (table 0x1656a8), by power state / 10.
void power_strategy(Mem& m, std::uint32_t systems, std::int32_t k);
// 0x75d5e: the player's engineer decides (`decide`: also sets the crew's wishes): the power
// state from the totals, the ship's condition flags (+0x2a/+0x2b), a strategy, emergency cuts,
// the end when the ship is lost (7b1c7, fallback), the warp core's two systems; returns the
// ship's condition 0..100.
// `esp`: the original's stack pointer at entry.
std::int32_t engineer_decides(Mem& m, Fallback& fallback, std::uint32_t record, bool decide, std::uint32_t esp);
// 0x75c38: an enemy's condition (flags as above), 0..100.
std::int32_t enemy_condition(Mem& m, Fallback& fallback, std::uint32_t record);
// 0x75adc: a computer engineer's turn (every 0x5af ticks): the condition into the ship (+0x44)
// and the record (+0xf4); an enemy dead in space under 20 starts its self-destruct (7515c
// countdown voice, fallback).
// `esp`: the original's stack pointer at entry.
void computer_engineer(Mem& m, Fallback& fallback, std::uint32_t record, std::uint32_t esp);

}  // namespace afu::space
