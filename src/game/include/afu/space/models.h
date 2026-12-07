// SPDX-License-Identifier: GPL-3.0-or-later
// The 3D library's model cache (0xba4a4 / 0xba96c / 0xba9f4): models (.3dv files, from OBJECT\ or
// the game folder) loaded once and shared, a cache entry per file (0x5c bytes: the name, +0x50
// extra users, +0x54 the model, +0x58 next) chained from [0x2369a8]. The file and memory routines
// of the library (0x9a7ed open, 0x9a9ce read, 0x9aae3 seek, 0x9a8fb close, 0x9a789 / 0x9a7bf
// memory, the 0x9a5b8.. error report) stay the platform's.
#pragma once
#include <cstdint>

#include "afu/space/mem.h"
#include "afu/space/pipeline.h"

namespace afu::space {

// 0xba4a4(name): the model, from the cache (one more user) or read in: the header (size, version
// 0x6e, vertex and surface counts up to 5000), the data from offset 0x1e, its offsets made
// pointers, a submesh program (negative count at +4) cleared and run once (0xc7d84). `esp` is the
// original's entry stack pointer: its buffers sit in the original's frame.
std::uint32_t load_model(Mem& m, Fallback& fallback, std::uint32_t esp, std::uint32_t name);
// 0xba96c(model): one user less; the last one frees the model, its textures (0xbb0a0) and the entry.
void release_model(Mem& m, Fallback& fallback, std::uint32_t model);

// 0x95298(name): a ship's 3D entity (0xb4 bytes; "bboard" names become "a", "b", ... by the count
// at 0x2113c0): its model "<name>.3dv" (0xba4a4, fatal when missing), a model record (0x68 bytes)
// and its materials "<name>.mtl" (0xbaacc). `esp`: the original's entry stack pointer (its names).
std::uint32_t create_entity(Mem& m, Fallback& fallback, std::uint32_t esp, std::uint32_t name);
// 0x95500(entity, keep_model): the entity freed (its +0x30 animated texture by 0x8941b), the model too
// unless kept.
void free_entity(Mem& m, Fallback& fallback, std::uint32_t entity, bool keep_model);

// 0x945f9(ship): a ship taken out of the fight: out of the ship list 0x211380 (+0 count, +4 the
// enemy, +0xc the player, ships from +0x10) and its kind's count (0x21138c); when no fighting
// ship is left the enemy is cleared and the player's ship stands down (weapons level 0, 0x7a2cc /
// 0x7515c), else the player looks for a new target (0x78440); then everything the ship owns is
// released (sensor blip 0x92ca0, script 0xa8ae4, 0x70430 / 0x70a3c, camera 0x8f619, 0x8a9c5,
// textures, 0x7af06, 0x93a87, its entities, sounds, 0x85d5c / 0x8879a, 0x7d070, its model unless
// its kind remains) and the alert reconsidered (0x7865d).
void remove_ship(Mem& m, Fallback& fallback, std::uint32_t ship);

// The material and texture caches: materials (.mtl, entries of 0x60 bytes: the name, +0x50 extra
// users, +0x54 count, +0x58 the materials, +0x5c next, from [0x23699c]) and textures (TEXTURE\
// IMG / LBM / PCX files decoded by 0xbeb94 / 0xbf428 / 0xbfa1c; entries of 0x5c bytes: +0x50
// users, +0x54 the texture, +0x58 next, from [0x236998]).
// 0xbaacc(model record, name): the model's materials (+0xc), from the cache or read in, each
// material (0x24 bytes, its texture name at +0x10) with its texture (0xb9dc8). `esp` as above.
void load_materials(Mem& m, Fallback& fallback, std::uint32_t esp, std::uint32_t model, std::uint32_t name);
// 0xb9dc8(name, material, model record): the material's texture (+0xc), from the cache or decoded;
// the first texture's palette becomes the model's (+0), later ones are freed.
void load_texture(Mem& m, Fallback& fallback, std::uint32_t esp, std::uint32_t name, std::uint32_t material, std::uint32_t model);
// 0xbb0a0(materials): one user less; the last frees the materials' textures (0xbb2fc) and them.
void release_materials(Mem& m, Fallback& fallback, std::uint32_t materials);
// 0xbb2fc(texture): one user less; the last frees its pixels (+0x14), +0x18 and it.
void release_texture(Mem& m, Fallback& fallback, std::uint32_t texture);
// 0xbccf8: the 3D library shut down: its two buffers (0x16cb80, the depth buffer 0x16cb7c) and
// every cache freed (0xba098: lists 0x2369a0, 0x2369a8 models, 0x23699c materials, 0x236998
// textures, 0x2369f4).
void shut_down_3d(Mem& m, Fallback& fallback);

}  // namespace afu::space
