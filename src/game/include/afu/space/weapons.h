// SPDX-License-Identifier: GPL-3.0-or-later
// Weapons in combat (space/weapons.cpp).
#pragma once
#include <cstdint>

#include "afu/space/mem.h"
#include "afu/space/pipeline.h"

namespace afu::space {

// 0x86e55: a homing turn step (1/0x4000 turns) towards an angle difference: the difference itself
// under 0x170, else 0x2b2 (up to a quarter turn) or 0x422, in its direction.
std::int32_t homing_step(std::int32_t difference);
// 0x8aac1: which side of a ship a point is on, as three bits (4, 2, 1) against three planes
// turned with the ship (the shields: 0..7).
std::uint32_t hit_side(Mem& m, std::uint32_t ship, std::uint32_t point);
// 0x87185: a new target for a torpedo that overshot: the first ship (not the player's) within
// 0x564 of its heading both ways; its owner hears it (75090 0x26) when it is the player's.
std::uint32_t retarget_torpedo(Mem& m, Fallback& fallback, std::uint32_t torpedo);
// 0x868ee: the torpedoes in flight (100 slots of 0x58 bytes at [0x210e98], [0x210e90] live) for
// this frame: each moves by its speed (+8) × dt along its angles; a hit (nearer than one step,
// against the target's motion and size) explodes (7a6e0), damages (8aac1 where, 93642 shield
// flash, 6def7 damage) and ends it; out of time (+0x20) or target gone it ends; otherwise it
// animates and draws, and a homing torpedo (+0) speeds up and turns towards its target, finding a
// new one (87185) when it has overshot. Not native yet (fallback): the steps named, sounds 75090.
// `esp`: the original's stack pointer at entry (where its callees' locals are).
void torpedoes(Mem& m, Fallback& fallback, std::uint32_t esp);

// 0x87b0c: a ship's phaser beams (+0x590 of 0x3c bytes at +0x59c, +0x594 live; beam: +4 the
// target's shield, +8 its drawing (8941b frees it), +0xc, +0x1c timed, +0x2c shield to restore,
// +0x30 ends, +0x34 started, +0x38 live). No target, the target unhittable (8ac6f) or the ship
// faded out: all beams dropped. Either ship cloaked (+0x28 bit 0x80): dropped, shields restored.
// Otherwise each beam drains its shield by (now - start) · 0xfbd3e (at least 1), the shield's
// display following; a drained shield or a timed beam's end drops it; the rest are drawn (87ec7).
// `esp`: the original's stack pointer at entry.
void phaser_beams(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t esp);

// 0x88250: where a beam leaves the ship: the beam's mount (+0x10) turned by the ship's angles.
void emitter_offset(Mem& m, std::uint32_t ship, float* out, std::uint32_t beam);
// 0x88af2: whether a phaser hits at this range and target speed: a roll of 100 under
// (1 - range/0xfbf4c)(1 - speed/0xfbf54)·0xfbf5c.
bool hit_chance(Mem& m, std::int32_t range, std::int32_t speed);
// 0x88b7d: weapon damage at a range: 0 beyond 0x2bf2, else ((0x2bf2 - range)/0x2ca + 0xfbf64)²
// · power / 0xfa (integer steps).
std::int32_t range_damage(Mem& m, std::int32_t range, std::int32_t power);
// 0x87ec7: a ship's live phaser beams this frame: each is placed at its mount and stretched to
// the target (+0x1c: with a wobble +0x20..+0x28), animated (89302); from the fourth frame on an
// untimed beam that hits (88af2) does power × time since last (0xfbd4e, at most the weapon's
// working level) damage by range (88b7d) on the shield facing it (a flash at the fourth frame),
// the beam now ending at the flash. Kind-6 ships also burn shields 0, 3 and 5 by 0x2ee. Drawn in
// tactical view; each beam's last time (+0x34) is now. `esp`: the original's entry esp.
void draw_phasers(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t esp);

// 0x87374: whether beam `index` may fire: the player's by its button (+0x94 of [0x1896a4],
// 0x40 each, +0x3c clear); a computer ship's front beam (0) at targets on sides 0, 1, 4, 5,
// its other (1) at the rest.
bool can_fire(Mem& m, std::uint32_t ship, std::uint32_t index);
// 0x88bfa: a ship's phaser accuracy (percent) against its target: |1 - |speed/0xfbf6c| ·
// |1 - size·range terms||, times 0xfbfa4.
std::int32_t phaser_accuracy(Mem& m, std::uint32_t ship);
// 0x8743d: a ship fires its phasers at its target (when it can be hit, the ship is not faded
// out, has phasers (+0x29 bit 2) and none are live). The player's against a kind-6 ship also
// sets off that ship's auto-defences (+0x7c4) and has its target fire back (recursion); a
// kind-6 computer ship says "Engaging auto-defenses."; with manual weapons on the player's
// bridge (+0x75) the weapons panel comes up (794f3, 79164, 7a2cc). Red alert (785e7). Out of
// range (0xfbd0e) only kind 6 fires (the player hears 0x28). Each beam that may fire (87374;
// computer's: its weapon over 0x19; player's: its button's shield) goes live with an animation
// "PHASER1.LBM" (890c0/8927c), timed (+0x30) for the computer, its shield to restore for the
// player; a roll over the accuracy (88bfa) misses with a random wobble (b8190 by the target's
// size) for 0x123 ticks. Then sounds and status (770b2 kinds 2/3, 7515c, 75090, the ship's
// own phaser sound by the camera's distance), the ships' flags and records (+0xc0 1 / 2), and
// 8f45c. `esp`: the original's entry esp (its locals at esp - 0x10 - …).
void fire_phasers(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t esp);
// 0x794f3: the Weapons Lock button ([[0x1896a4]+0x48]+0xaa0) set or cleared and redrawn on the
// tactical panel (315c7). Locking with the player's ship blind / half blind or alone: Data says
// no (75090 0x6b) and it clears again. Else every working phaser bank and tube (systems of kind
// 1 / 2 without damage) is charged full (+0x34, +0x98, +0x90 = +0x38), the lock sound (75383
// 0x1b), and an enemy with a script hears of it (770b2, event 0). `esp`: the entry esp.
void weapons_lock(Mem& m, Fallback& fallback, bool on, std::uint32_t esp);

// 0x86edf: where launcher `index` (+0x56c, 0xc each) is, turned by the ship's angles.
void launcher_offset(Mem& m, std::uint32_t ship, float* out, std::uint32_t index);
// 0x87290: which torpedo tube faces a target: 6 (fore) for sides 0, 1, 4, 5, else 7 (aft).
std::uint32_t torpedo_tube(Mem& m, std::uint32_t ship, std::uint32_t target);
// 0x85e1a: a ship fires torpedoes at its target (`homing`; fanned over `spread` 1/0x4000 turns,
// the player's by its setting 0x210e94). Kind-9 objects only flag it (+0x2b 0x10). Red alert;
// the player's against a kind-6 ship sets off its auto-defences. The tube (87290) gives the
// count: the player's loaded torpedoes (its tube record, at most what is ready), the computer's
// 2 + a random number by difficulty, out of its stock (+0xa0; sound 0x1a), none without a
// working tube. Each torpedo takes a free slot of the 100 (at most 99 live): its speed by the
// ship's speed and the tube (at least 525), its reach by range (0xfbccc), launched from the
// launcher with a random jitter, heading along the ship (aft: turned half round) fanned out, an
// animation from +0x560 at a random frame, its target, its times (lifetime 0x2d81, homing after
// 0x246 or 0x640, staggered starts). Too near (0xfbc73) or nothing to fire: the player hears it.
// Then status, flags, 8f45c, and the launch sound by the camera's distance. `esp`: the
// original's entry esp.
void fire_torpedoes(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint8_t homing, std::int32_t spread, std::uint32_t esp);

}  // namespace afu::space
