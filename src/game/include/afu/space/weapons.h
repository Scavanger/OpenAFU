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
void torpedoes(Mem& m, Fallback& fallback);

}  // namespace afu::space
