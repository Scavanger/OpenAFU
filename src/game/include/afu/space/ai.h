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
// `esp`: the original's stack pointer at entry.
void ship_tactics(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t esp);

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

// 0x7821d: a ship's strongest shield (the player's 8, others 2; by +0x30): its index, with a
// MonoPrint; none: 0; no record: -1.
std::int32_t strongest_shield(Mem& m, Fallback& fallback, std::uint32_t record);
// 0x78046: its weakest shield (below 0x270f), with a MonoPrint (-1 if none; no record: -1).
std::int32_t weakest_shield(Mem& m, Fallback& fallback, std::uint32_t record);
// 0x78137: against a target that can be hit, the ship turns (+0x160..+0x168 at 75 or 0) to face
// its strongest shield (7821d) towards the side the target is on (8aac1).
void face_strong_shield(Mem& m, Fallback& fallback, std::uint32_t ship);
// 0x77ee9: the ship heads for a point `distance` off the target on the side of its weakest shield
// (78046), turned with the target (+0x1b8 course, +0x1c4 set).
void flank_weak_shield(Mem& m, Fallback& fallback, std::uint32_t ship, std::int32_t distance);
// 0x7831d: "sudden impact": the ship heads straight for its target; near (under 0xf8ff4) it
// stops pushing and, unless the target is cloaked, fires all (85e1a) and phasers (8743d); far it
// pushes at 500 and fires (85e1a).
void sudden_impact(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t esp);
// 0x77eaf: warp away (8e8c1, fallback) while the target is there.
void warp_away(Mem& m, Fallback& fallback, std::uint32_t ship);
// 0x7d55e: a tactics script hands over to its next page (+0x14 to +0xc, +0x58 set), or a
// MonoPrint without one.
void delegate_script(Mem& m, Fallback& fallback, std::uint32_t script);
// 0x7865d: red alert off (unless 0x210d54): 826ff / 6d1b4 by the alert flags 0x210df4, a redraw
// (0x210e04) if it was on (0x210dc0 cleared).
void alert_off(Mem& m, Fallback& fallback);
// 0x8512e: the enemy got away (beyond 110000): Data's line for its kind (+0x18: 0 → 0x76 if
// [0x167f90], 1 → 0x72, 3/9 → 0x74, 5 → 0x73, 7 → 0x75; 75090), then red alert off.
void enemy_escaped(Mem& m, Fallback& fallback);
// 0x785e7: red alert on (unless 0x210d54, or a two-object scene with a kind-8 second object):
// 826a4 / 6d13c by 0x210df4, a redraw if it was on; 0x210dc0 = 1.
void alert_on(Mem& m, Fallback& fallback);

// 0x95059: the player's target becomes object `index` of the scene (not the player's ship, not
// gone, hittable): the old one's mark (+0xc8) back to 1, the new one's 2, the target box
// (91368), the player's ship's target; returns it (or 0).
std::uint32_t choose_target(Mem& m, Fallback& fallback, std::uint32_t index);
// 0x951c1: the next (step 1) or previous (-1) object of the scene as the target (95059), up to 9
// tries from the current one ([[0x211380]] +8); none: no target, the target box emptied, the
// panel redrawn. Returns the new target (or 0).
std::uint32_t cycle_target(Mem& m, Fallback& fallback, std::int32_t step);
// 0x84f9c: the scene object whose screen mark (+0x71c, +0x720) is within 8 pixels of the mouse
// (record: +0xc x, +0x10 y); -1 for none.
std::uint32_t object_under_mouse(Mem& m, std::uint32_t mouse);
// 0x78440: a ship looks for a target: the first object (not its target or itself) that is not
// cloaked, within 0xf8ff8 when the ship can look (+0x28 bit 4), hittable, and over 0x28 stronger
// (+0x44) than its target; else, with no target and others about, the last one seen (for the
// computer's ships the player's ship). Its target's log number becomes the player's target (95059).
void acquire_target(Mem& m, Fallback& fallback, std::uint32_t ship);

// 0x768b7: how a fight stands for a ship, by strength (+0x44) against its opponent (the
// player's ship against its target; others against the player's ship): 5 even (within 0x1c),
// 7 / 10 ahead (by up to 0x31 / more), 6 / 9 behind.
std::int32_t fight_standing(Mem& m, std::uint32_t ship);
// 0x770b2: a ship's script for event `event` (+0xd0 + 4·event; once, record +0xc8 bit) runs:
// the condition (a5939) and results (a27a7) with an event record (event 2, the ship's script
// object +0xcc) at frame - 0x28, then 76ca6. `esp`: the original's entry esp.
void ship_event(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t event, std::uint32_t esp);
// 0x76c68: no script request pending (0x21157c..0x211584 all set, 0x167f8c = -1).
void clear_script_request(Mem& m);
// 0x76ca6: acts on what the scripts asked for. A pending room change (record [0x2115b8]: +0x20
// 0xfe, +0x24 0 or 0x5f) ends combat: alert off, the exit code 0x210ae8 = room << 8 | 0xfe,
// 0x210df8 set. The request byte 0x211584: 7 runs the bridge conversation (63278) until the
// combat ends, then 77265 (and on to 13 if asked); 8 a voice (0x5a); 11 a camera choice
// (0x167f8c) and 12 alert off, 15 alert on, 16 alert off with everyone's auto-defences staggered
// by 0x5af, each then cleared; 13 leaves combat (screen 23940/14964); 14 nothing; others are
// cleared. Returns whether the conversation ran.
bool script_effects(Mem& m, Fallback& fallback);
// 0x7703a: an object's "hurt" script entries (+4 object, its +0x44 script +0x10) run once
// (RunEntries a26ec, fallback; object +4 bit 0x80, script +0xa set), then 76ca6.
void hurt_entries(Mem& m, Fallback& fallback, std::uint32_t event);
// 0x76b95: a ship's script status: an object with a script (+0xcc +0x44) and a record: hurt but
// alive (0 < +0x44 < +0x40) its "hurt" entries run once (7703a, event 6 record at frame - 0x18);
// then the standing event (768b7, 770b2) and 76ca6. `esp`: the original's entry esp.
void ship_status(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t esp);

}  // namespace afu::space
