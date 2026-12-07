// SPDX-License-Identifier: GPL-3.0-or-later
// The 3D library's texture decoders, reading the open file through 0x9a950 (a byte; block counts)
// and 0x9a9ce (a run): IMG = GIF (0xbeb94, LZW 0xbedf4, extensions 0xbf2f0).
#pragma once

#include <cstdint>

#include "afu/space/mem.h"
#include "afu/space/pipeline.h"

namespace afu::space {

// 0xbeb94(info, esp): a GIF into info (+0 width, +2 height (16-bit), +4 colour bits, +6 flags,
// +8 background, +0xc palette, +0x10 pixels). 0 when done; 1 not a GIF / end of file, 2 a short read
// (a local palette always counts as one: the original compares its size with 0x2c), 3 a short
// block, 4 a bad code, 5 a first code of "next", 6 no memory, 7 a bad code size. `esp` is the
// original's entry stack pointer (its header buffers are in its frame).
std::uint32_t decode_gif(Mem& m, Fallback& fallback, std::uint32_t info, std::uint32_t esp);

// 0xbf428(info, esp): an IFF picture (ILBM, or "PBM " chunky: flag 0x238174) into info: BMHD 0xbf4c4
// (kept at 0x16cbf8 while decoding), CMAP 0xbf5e4 (0x16cc00, info+0xc), BODY 0xbf6c0 (0x16cbfc,
// info+0x10; rows by 0xbf888 (ByteRun1) into 0x237174, planes to bytes 0xbf920). 0, or 2 when a
// chunk is missing.
std::uint32_t decode_lbm(Mem& m, Fallback& fallback, std::uint32_t info, std::uint32_t esp);

// 0xbfa1c(info): a PCX (8-bit, palette from the file's end) into info; rows by 0xbfb70 (RLE over the
// header's bytes per line, 0x238176). 0, 2 not a PCX / no palette, 6 no memory.
std::uint32_t decode_pcx(Mem& m, Fallback& fallback, std::uint32_t info);

}  // namespace afu::space
