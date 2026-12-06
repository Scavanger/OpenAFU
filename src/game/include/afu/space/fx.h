// SPDX-License-Identifier: GPL-3.0-or-later
// Object effects around rendering (space/fx.cpp).
#pragma once
#include <cstdint>

#include "afu/space/mem.h"
#include "afu/space/pipeline.h"

namespace afu::space {

// 0x7adc9: before an object is drawn: its texture swaps (+0x11c: count, then lists of "on"
// textures, "off" textures and the slots they go into) put the "on" ones in, and with a
// translucency (+0x110) its first +0x118 materials get it. No material: the original's fatal
// error (fallback).
void object_effects_on(Mem& m, Fallback& fallback, std::uint32_t object);
// 0x7acea: after: the "off" textures back, the materials' translucency cleared.
void object_effects_off(Mem& m, std::uint32_t object);

// 0x7c5af: an object's translucency effect ends (+0x7c0 = 0); with +0x29 bit 0x20 it starts
// fading back (+0x114 = -0x444) with sound 0x3f (75090, fallback).
void effect_ends(Mem& m, Fallback& fallback, std::uint32_t object);
// 0x7c78b: when the ship's effect time (+0x7c0) has come: it ends, and its first run of kind-7
// systems get random working parts 0..20.
void effect_timer(Mem& m, Fallback& fallback, std::uint32_t ship);

// 0xbb658: a render object's position (+0) from a game position: (x, -z, y).
void place_object(Mem& m, std::uint32_t object, std::uint32_t position);
// 0xbb69c: a render object's angles (+0xc..+0x14), masked to a turn.
void turn_object(Mem& m, std::uint32_t object, std::uint32_t a, std::uint32_t b, std::uint32_t c);
// 0x8c4b1: the yaw and pitch (1/0x4000 turns) of the line from (x2, y2, z2) to (x1, y1, z1).
void angles_between(const float* p1, const float* p2, std::int32_t out[2]);
// 0x89302: an animated texture's frame for now (record: +0 animation (+4 frame time, +0xc
// frames, +0x14/+0x18 size, +0x1c frames' pixels), +4 slot, +8 texture, +0x10 last step,
// +0x14 frame, +0x18 buffer, +0x1c compressed (333ad, fallback)); returns the frame. No record:
// a MonoPrint and 0.
std::int32_t animate_texture(Mem& m, Fallback& fallback, std::uint32_t record);
// 0x93831: a ship's shield flash (+0x70c): turned and placed on the ship's surface towards the
// hit (+0x70c +0x1c), animated, drawn in tactical view; when its animation ends it is freed
// (8941b, fallback) and +0x710 cleared. `stale_roll`: the original passes an uninitialised local
// as the flash's roll (the dword 0x30 below its stack pointer at entry).
void shield_effect(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t stale_roll);

// 0x8c45b: an effect drifts: position (+4) += velocity (+0x10), its render object (+0xb0) placed.
void drift_effect(Mem& m, std::uint32_t effect);
// 0x7a826: an object's explosion (+0x704): animated; at its last frame a random texture swap
// (7b030, fallback); drifts; drawn in tactical view; freed (8941b) when the animation ends
// (+0x708 cleared). Without an animation: a MonoPrint and +0x708 cleared.
void explosion_effect(Mem& m, Fallback& fallback, std::uint32_t object);

// 0x7c614: an object's translucency fades by +0x114 per frame: fully faded in (0x4000) it holds
// for 0x16bc ticks (+0x7c0); fully clear it stops and the targets are refreshed (91368, 78440 for
// the player's ship; fallback); its first +0x118 materials follow.
void fade_effect(Mem& m, Fallback& fallback, std::uint32_t object);

// 0x7b030: a damaged object (+0x29 bit 8) shows texture swap `k` (+0x11c): material k's texture
// goes to the "off" list and the "on" texture into the material, once. Missing lists or index:
// MonoPrint; no material: the original's fatal error (fallback).
void swap_texture(Mem& m, Fallback& fallback, std::uint32_t object, std::int32_t k);

// 0x7ca4d: a ship's self-destruct countdown (+0x7a8, the time it blows): when it has come, +0x2a
// bit 8 and the destruction (7b1c7, fallback); otherwise near each whole second (within 0x24
// ticks of 0x123) with 7, 5, 3 or 1 seconds left, "n seconds until detonation" in its log.
void detonation_countdown(Mem& m, Fallback& fallback, std::uint32_t ship);
// 0x7a6e0: an object starts exploding (unless it is, +0x708): +0x28 bits 8 and 0x10, one of three
// explosion animations (0x210d78; 890c0, fallback) on its explosion (+0x704 +0x30), loaded
// "BOOM.LBM" (8927c), sound "nEXPLO.MAC" n = 1..4 (74bb4), at the object's position. No
// animation: MonoPrint and not exploding.
void start_explosion(Mem& m, Fallback& fallback, std::uint32_t object);
// 0x93642: a hit on a ship's shield `shield` (with a shield flash +0x70c, not already showing):
// +0x28 bit 8, the flash at the ship; if the shield has strength (+0x564 +0x20, 0x9c each, +0x30)
// its animation (890c0), sound "SHELDHT2.MAC", 8f45c(ship, 3, +0xc8 | 0x8000), "SHIELD.LBM"; the
// player's ship flashes the palette half the time; the flash faces `side` (+0x1c).
void shield_hit(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t side, std::int32_t shield);

}  // namespace afu::space
