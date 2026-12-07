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
// `esp`: the original's stack pointer at entry.
void detonation_countdown(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t esp);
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

// 0x7b1c7: an object is destroyed (unless it already is, +0x28 bit 0x80, or is dead, +0x24).
// The player's ship: its target told (770b2 kind 7), kind-9 objects stopped (7cb69). Another
// ship with a destruction script (+0xfc; once, record +0xc8 bit 0x800): the script runs
// (a5939/a27a7 with an event record at `frame - 0x58`), then while the player's ship can see it
// it self-destructs in 0xb5e ticks (+0x7a8), or with event 7 waits 0x5af (+0x7c4). Then: six
// debris pieces "<name>.pc1".."pc6" (generic scaled by size against the player's ship, or the
// kind's name at 0x165840; "DAMAGE" if missing) flung at random with fire, an explosion, sounds
// 0x70 and 0x6c..0x6f, and when it was rammed (+0x2a bit 8) its target takes three hits by
// distance; "SHIP DESTROYED" in its log. `frame`: the original's frame pointer (entry stack
// pointer - 0x10), whose locals hold the event record and the file names.
void destroy_ship(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t frame);
// 0x7c834: the self-destruct countdown ([0x210d8c] the clock at zero): its seconds printed
// (b0b03, into the original's frame), the player's ship destroyed at zero (+0x2a bit 8, 7b1c7),
// warnings at 16..14 s (7515c 0x58), 11..10 s and 6..4 s (75090 0x57, 0x59), and on the
// engineering panel the eight digits drawn (329bc) and marked dirty. `esp`: the entry esp.
void self_destruct_countdown(Mem& m, Fallback& fallback, std::uint32_t esp);
// 0xbb498 / 0xbb4cc: a submesh of a model hidden / shown (a model with a submesh program keeps
// its flags in the program record and both set them).
void hide_submesh(Mem& m, std::uint32_t model, std::int32_t index);
void show_submesh(Mem& m, std::uint32_t model, std::int32_t index);
// 0x7cb69: one step of a ship's cloak (`uncloak` false) or decloak: at its time (+0x7e8; the
// next is (clock + 0x91) >> 1, as the original computes it) the camera looks (8f3d6 shot 0xc),
// the cloak stage (+0x7e4, 0..6) moves one on: the stage's nine submeshes (0xc + 9 × stage)
// hidden, the next stage's shown; at the end the cloaking bit (+0x2b 0x10) goes off.
void cloak_step(Mem& m, std::uint32_t ship, bool uncloak);

// 0x890c0: a new animated texture for an animation ("TRPS" header; +0x14/+0x18 size, +0x1c
// frames, +0x84 compressed: then a frame buffer): 0x20 bytes (+0 animation, +8 its 0x1c-byte
// texture, +0x18 buffer, +0x1c compressed) allocated (276ec, fallback, `file` the caller's
// name); errors: MonoPrint and 0.
std::uint32_t new_anim_texture(Mem& m, Fallback& fallback, std::uint32_t animation, std::uint32_t file);
// 0x8941b: an animated texture freed (27714) with its buffer and texture; null: MonoPrint.
void free_anim_texture(Mem& m, Fallback& fallback, std::uint32_t texture);
// 0x88fa4: the material of a material list (+0xc, 0x24 each, until one without a texture)
// named `name` (at +0x10), or 0.
std::uint32_t find_material(Mem& m, std::uint32_t list, std::uint32_t name);
// 0x8927c: an animated texture takes over a render object's material `name` (8fa4): it shows
// in that material (+0xc texture, material +0xc = the texture's +8).
bool attach_anim_texture(Mem& m, std::uint32_t object, std::uint32_t texture, std::uint32_t name);

// 0x7bd96: the wrecks (list [0x210d88] of 0x430-byte records from 7b1c7) this frame: each
// piece spins (+0x3d8 spin × dt) and flies (+0x348 velocity × dt), drawn in tactical view; its
// fire waits for its time (+0x28; sound 0x6e) then burns (89302) and drifts with it, freed at
// its end. After +0x424 the wreck's materials fade in (+0x222 a frame). After +0x428 it is
// gone: fires released (95500), pieces freed (27714; their materials too, 9518c decides), the
// target box cleared if it was the target (951c1, and the panel when only the player's ship
// is left), a voice by the ship's kind (75090), its "destroyed" script entries (76fb9, event 6
// at frame - 0x3c), the object deleted (945f9); the player's ship's wreck ends the game
// (0x210ae8 = 0x1fe). `esp`: the original's entry esp.
void wreck_frame(Mem& m, Fallback& fallback, std::uint32_t esp);

// 0x77265: the space screen's frame picture back (screen library 0x237a0, 0x14964, 0x1499c,
// 0x14a94, 0x345ba by fallback; the panel picture in tactical view) and a full redraw (0x210e04).
void redraw_space_screen(Mem& m, Fallback& fallback);
// 0x9677d(object): a kind-6 object (the passage): every 0x12 ticks it turns (+0x150 += 0x10 as a
// dword); when the player's ship (not leaving) comes within 5000 the screen fades (0x23940), a
// message and sound play (0x19dc1 / 0x1a1c6 with a buffer in the original's frame, 0xc0a56(3)
// unless 0x18955b), the screen is redrawn, every system goes off (0x6ed42) and the player's ship
// is put 24000 before the object, stopped, its record from +0x1c8 cleared (0xb1560) and the
// camera on it. `esp`: the original's entry stack pointer.
void passage_frame(Mem& m, Fallback& fallback, std::uint32_t object, std::uint32_t esp);

}  // namespace afu::space
