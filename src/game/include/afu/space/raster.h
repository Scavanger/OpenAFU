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
  // 0xbde24(rows) / 0xbe0ac(rows): the span routine for the set-up triangle (not native yet).
  virtual void spans(bool two_pass, std::int32_t rows) = 0;
};

// 0xbcd70 (two_pass false) / 0xbceb8 (true): (list, colour, style, count, translucency).
void draw_polygon(Mem& m, RasterHost& host, bool two_pass, std::uint32_t list, std::uint32_t colour,
                  std::uint32_t style, std::int32_t count, std::int32_t translucency);
// 0xbcd34: a new frame: the row table cleared, the counters zeroed.
void begin_frame(Mem& m);

}  // namespace afu::space
