// SPDX-License-Identifier: GPL-3.0-or-later
// Ship flight (space/flight.cpp and around).
#pragma once
#include <cstdint>

#include "afu/space/mem.h"
#include "afu/space/pipeline.h"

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

// 0x8bc67: the ship moves for the time since its last move: turn rates from its helm (+0x160)
// or, when `steered` (autopilot), from its course; speed eased towards the throttle; position,
// velocity, the render object (+0xc4) and the track history (+0x1c8, 0x2d0 bytes) updated.
void move_ship(Mem& m, std::uint32_t ship, bool steered);

// 0x8f210: the two points are nearer than `limit` (true for NaN, as the original's compare).
bool nearer_than(const float* a, const float* b, float limit);
// 0x8e5a1: ship `a` may hit ship `b` this move: within 8000, not both slow and apart, and near
// now, near after one velocity step, or near against their relative speed. `b` ignored when
// +0x24 is set or +0x28 has 0x80.
bool may_collide(Mem& m, std::uint32_t a, std::uint32_t b);

// 0x8e045: four values (p[0..2] steering, p[3]) smoothed through a 4-row history at `state`
// (8 floats per row: 4 smoothed, 4 raw): a value whose sign flipped against the last raw one
// is quartered (p[0..2]); the new smoothed value = ((sum of the column's smoothed and raw
// history + 2·value) / 10 + last smoothed) / 2, written to the history and back to p.
void smooth_steering(Mem& m, std::uint32_t state, const std::uint32_t p[4]);

// 0x8c55b: the turn towards a point (`target`, 3 floats) seen from the ship: out[0] yaw and
// out[1] pitch in ±128, out[2] roll in ±64 (1/0x4000 turns, wrapped to ±0x2000), under 32 → 0.
void steer_towards(Mem& m, std::uint32_t ship, std::uint32_t target, std::uint32_t out);

// 0x8ac6f: the ship is in state 0x4000 (+0x110), not the player's, with +0x29 bit 0x20 (hits it
// take the heavy damage).
bool heavy_impact(Mem& m, std::uint32_t ship);
// 0x8b634: the ship's motion step. Ships under the computer's helm (not the player's ship unless
// +0x554 or [0x1896a4]+0x75) steer: away from their target when they may collide (both take
// damage, perhaps explode, when they touch), else towards the course point +0x1b8 when +0x1c4
// is set and +0x7d0 has passed; the turn is smoothed (8e045). Then the ship moves (8bc67).
// Not native yet (fallback): 27eac MonoPrint, 92bc8 message, 6d830 damage, 7a6e0, 7b1c7.
// `esp`: the original's stack pointer at entry (its callees' frames are placed as the original's).
void ship_motion(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t esp);

// 0x94c83: one ship's frame (every ship in the list, every frame): engineering (727c6), timers
// (7ca4d, 7b1c7), engine speed, tactics (77324, or for the player's ship its script), motion
// (8b634); in tactical view (mode 7) its effects and 3D render (bb504) and, for the player's
// target with the sensor box on, the box (or 9694c); explosions (7a826), shields (93831) and
// weapons (87b0c). Not native yet (fallback): 9677d, 7ca4d, 7b1c7, 78440, 7d458, 7cb69, 7c614,
// 9694c, 7a826, 93831, 87b0c.
// `esp`: the original's stack pointer at entry (its callees' locals are placed as the original's).
void ship_frame(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t esp);

// 0x8c86c: the player's flight keys this frame, on the steering record `state` (the player's
// ship +0x15c: +4 pitch, +8 yaw, +0xc roll, +0x10 throttle, +0x14 stopped, +0x1c last key,
// +0x20.. key times). Key repeat steps by time since the last press (clamped 0.01..1). Mapped
// keys (97f95): turn, throttle, all stop (voice 10), fire phasers / torpedoes (8743d / 85e1a,
// once per 0x123 ticks), 79bf4, 8f924, next/previous target (951c1), 8a7d2, 8a5df. Others: camera
// shots (8f3d6), camera turn (8fb92), 978e4, 97e30, and with the cheat prompt (0x20fb74) the
// cheats. Released turns ease off over 0xfc3b0.. ticks; a change on a scripted ship's helm
// updates the bridge display. All clamped to ±100. `esp`: the original's entry esp.
void flight_keys(Mem& m, Fallback& fallback, std::uint32_t state, std::uint32_t esp);
// 0x97f95: which of the 16 key bindings (0x211404) a key is (-1: none); the index is left in
// 0x2113e0 as the original leaves it.
std::int32_t key_binding(Mem& m, std::uint32_t key);
// 0x7c554: a ship that takes heavy hits (+0x29 bit 0x20, not in state 0x4000) starts its 0x444
// tick manoeuvre (+0x114) with Data's warning (75090 0x3e).
void start_evasion(Mem& m, Fallback& fallback, std::uint32_t ship);
// 0x82e27: the space screen's input for a frame: the mouse (27bff into 0x210dc4), the flight keys
// (8c86c), then the panel buttons (list: count, 0x54-byte records: +0 shown, +4..+0x10 box,
// +0x1c kind, +0x20 data, +0x24 sound, +0x28 next time, +0x34 hover, +0x38/+0x3c/+0x40 click
// handlers, +0x44 highlight, +0x48/+0x4c hover handler). A click on a button plays its sound and
// runs its handlers (kind 1 again after 0x48 ticks, 0x24 on the engineering panel); a click
// elsewhere picks a ship on the screen (84f9c, 95059). Then the two command buttons (kind 1:
// 0 leaves, 1 engages the warp / leaves, 6abeb or 6ad1a deciding) and button 0x22 (kind 7).
// Returns 1 when space ends this frame. `esp`: the original's entry esp.
std::uint8_t space_input(Mem& m, Fallback& fallback, std::uint32_t list, std::uint32_t esp);

}  // namespace afu::space
