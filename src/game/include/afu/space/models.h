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

}  // namespace afu::space
