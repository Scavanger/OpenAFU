// SPDX-License-Identifier: GPL-3.0-or-later
// What a ship owns, released when it leaves the fight (called from RemoveShip 0x945f9).
#pragma once
#include <cstdint>

#include "afu/space/mem.h"
#include "afu/space/pipeline.h"

namespace afu::space {

// 0x92ca0(bit): the sensor-blip bit cleared in [0x21137c].
void clear_blip(Mem& m, std::uint32_t bit);
// 0x70430(engineering): its systems' power links cut (+0x88 / +0x8c of each 0x9c-byte system, when
// not shared or it is the player's [0x1896a8]: 0x71968 resets the power use), its lists freed (0x71750).
void cut_engineering(Mem& m, Fallback& fallback, std::uint32_t eng);
// 0x71968(engineering, 0 = the player's): power use reset (systems +0x58 / +0x5c, the 70 meters
// at 0x161388, totals).
void reset_power(Mem& m, std::uint32_t eng);
// 0x71750(engineering): its eight lists freed (in another order when shared).
void free_engineering_lists(Mem& m, Fallback& fallback, std::uint32_t eng);
// 0x70a3c(engineering): freed with its systems.
void free_engineering(Mem& m, Fallback& fallback, std::uint32_t eng);
// 0x8f619(object): its camera requests dropped (table [0x211340], 50 of 0x18 bytes), the next picked.
void drop_camera_requests(Mem& m, std::uint32_t object);
// 0x8a9c5(ship): its sensor-view marker wiped.
void wipe_sensor_marker(Mem& m, std::uint32_t ship);
// 0x7af06(textures, instanced): a ship's texture swaps undone and freed.
void free_texture_swaps(Mem& m, Fallback& fallback, std::uint32_t textures, bool instanced);
// 0x88f50(texture): freed with its data.
void free_texture(Mem& m, Fallback& fallback, std::uint32_t texture);
// 0x789b4(anim): an animation ("TRPS") freed (fatal when it is not one); returns 1.
std::uint32_t free_anim(Mem& m, Fallback& fallback, std::uint32_t anim);
// 0x93a87(ship): its shield animation freed.
void free_shield_anim(Mem& m, Fallback& fallback, std::uint32_t ship);
// 0x85d5c(ship, keep_model): its torpedo launcher freed (live torpedoes of it stopped, 0x872ea).
void free_torpedo_launcher(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t keep);
// 0x872ea(ship): its torpedoes (100 of 0x58 bytes at [0x210e98]) stopped, the count 0x210e90 redone.
void stop_torpedoes_of(Mem& m, std::uint32_t ship);
// 0x8879a(ship, keep_model): its phaser emitters freed.
void free_phasers(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t keep);
// 0x7d070(ship): its tactics script detached (0x7cf24 frees it).
void detach_tactics(Mem& m, Fallback& fallback, std::uint32_t ship);
void free_tactics(Mem& m, Fallback& fallback, std::uint32_t tactics);

}  // namespace afu::space
