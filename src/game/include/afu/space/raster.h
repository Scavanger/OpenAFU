// SPDX-License-Identifier: GPL-3.0-or-later
// The polygon drawers (0xbcd70, 0xbceb8) and their triangle setup (0xbcfc8..0xbd8a3): a polygon is
// cut into a fan of triangles, each sorted by height and given its edge and gradient steps (16.16
// and 2.30 fixed point) in the descriptor at 0x236e14, then handed to a span routine.
#pragma once
#include <cstdint>

#include "afu/space/mem.h"

namespace afu::space {

class RasterHost {
 public:
  virtual ~RasterHost() = default;
  // 0xbde24(rows) / 0xbe0ac(rows): the span routine for the set-up triangle.
  virtual void spans(bool two_pass, std::int32_t rows) = 0;
  // A span filler of the original (program address, no arguments) that is not native yet.
  virtual void filler(std::uint32_t original) = 0;
};

// 0xbde24: the span filler for the set-up triangle chosen (by kind, gradients, translucency) and
// run over `rows` rows. Fillers not native yet go to host.filler.
void fill_triangle(Mem& m, RasterHost& host, std::int32_t rows);
// 0xbe0ac: the same for the two-pass draw: no depth test or write (its own 100 fillers and the
// row steppers 0xbe304 / 0xbe3a8).
// 0xbdc60: at detail levels 2 and above ([0x16cad0]) the 3D view drawn at half size
// ([0x211ed4] x [0x211ee8] pixels from [0x211ed8] + [0x2114ac], pitch [0x2114c0]) is doubled in
// place from the bottom right: each pixel twice across, the one between a blend of its neighbours
// (table 0x250484); level 2 blends the lines between rows too, higher levels copy.
void double_view(Mem& m);
void fill_triangle_no_depth(Mem& m, RasterHost& host, std::int32_t rows);

// 0xbcd70 (two_pass false) / 0xbceb8 (true): (list, colour, style, count, translucency).
void draw_polygon(Mem& m, RasterHost& host, bool two_pass, std::uint32_t list, std::uint32_t colour,
                  std::uint32_t style, std::int32_t count, std::int32_t translucency);
// 0xbcd34: a new frame: the row table cleared, the counters zeroed.
void begin_frame(Mem& m);

}  // namespace afu::space
