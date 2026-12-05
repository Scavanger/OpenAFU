// SPDX-License-Identifier: GPL-3.0-or-later
// Away-team effects: the phaser beam (movement/phasanim.cpp, 0x41f14..0x423a9, used by 0xab55e)
// and the transporter dissolve (bridge/energize.cpp 0x62be4).
#pragma once
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include "afu/sprite/render.h"

namespace afu::away {

// 0x34e62: a line in one colour, drawn only when both ends lie inside the clip box (0x159518..);
// Bresenham as 0x34ef4 does it (top to bottom, x-major when |dx| >= |dy|).
void draw_line(sprite::Canvas& c, int x0, int y0, int x1, int y1, std::uint8_t colour);

// A resource list (u16 count, count+1 u32 offsets, entries); phaser.anm entries are raw pictures
// (u16 width, u16 height, pixels; 0x0d blank).
std::vector<sprite::Picture> load_raw_pictures(std::span<const std::uint8_t> file);

// The phaser beam object (0x2101c0, set up by 0x4201e). The beam runs from the target (x0, y0),
// where the blast shows, to the shooter's phaser (x1, y1).
struct PhaserBeam {
  bool on = false;
  int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  int off_x = 0, off_y = 1;   // +8/+0xa: the side lines' offset (across the beam)
  int segments = 8;           // +0xe: 8, 16, 32 or 64 by the beam's length
  std::vector<std::pair<int, int>> points;  // +0x24: segments + 1 points from (x0,y0) to (x1,y1)
  int stage = -1;             // +0x2c + 4 * +0x30: 0..15 (-1: not drawn yet)
  std::int32_t depth = 0;     // its window's depth: the target's - 10
};
// 0x4201e
PhaserBeam make_phaser_beam(int x0, int y0, int x1, int y1);
// 0x423a9 (one stage): the lines, then the blast picture `blast[count * stage / 16]` at half size.
void draw_phaser_beam(sprite::Canvas& c, const PhaserBeam& b, const std::vector<sprite::Picture>& blast);

// Watcom's rand(): next = next * 1103515245 + 12345, (next >> 16) & 0x7fff.
struct WatcomRand {
  std::uint32_t next = 1;
  void seed(std::uint32_t s) { next = s; }
  int operator()() {
    next = next * 1103515245u + 12345u;
    return int((next >> 16) & 0x7fff);
  }
};
// 0x62be4's dissolve: a fresh copy of `picture` (w x h) with 4x4 blocks blanked by the masks of
// level 0 (all blank) .. 6 (none), one random mask per block (table 0x160cb4). Blocks at the right
// edge run on into the next row, as in the original.
void dissolve(std::vector<std::uint8_t>& out, const std::vector<std::uint8_t>& picture, int w, int h, int level,
              WatcomRand& rand);

}  // namespace afu::away
