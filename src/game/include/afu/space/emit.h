// SPDX-License-Identifier: GPL-3.0-or-later
// 0xbbbe8: a submesh's visible faces become polygons (corner lists with shade, fog and texture
// coordinates), are clipped when needed and handed to the polygon drawers.
#pragma once
#include <cstdint>

#include "afu/space/mem.h"

namespace afu::space {

// The steps below polygon emission (not native yet, or native elsewhere).
class EmitHost {
 public:
  virtual ~EmitHost() = default;
  // 0xbdac4(normal, colour): the colour lit for the face. `negated`: the normal turned round (a
  // back face drawn anyway); the original passes a copy in its stack frame then.
  virtual std::uint32_t shade_colour(std::uint32_t normal, bool negated, const float* negated_normal,
                                     std::uint32_t colour) = 0;
  // 0xc0154(fog, colour): the colour faded into the fog.
  virtual std::uint32_t fog_colour(std::int32_t fog, std::uint32_t colour) = 0;
  // 0xc8fb8(style, &count): the polygon at 0x26184c / 0x261dc4 clipped to the view; returns the
  // clipped corner list (0: nothing left) and its corner count.
  virtual std::uint32_t clip(std::uint32_t style, std::int32_t& count) = 0;
  // 0xb9bb0(list, count).
  virtual void prepare(std::uint32_t list, std::int32_t count) = 0;
  // 0xbceb8 (two-pass) or 0xbcd70(list, colour, style, count, texture).
  virtual void draw(bool two_pass, std::uint32_t list, std::uint32_t colour, std::uint32_t style, std::int32_t count,
                    std::uint32_t texture) = 0;
};

void emit_polygons(Mem& m, EmitHost& host, std::uint32_t mesh);

// 0xbdbd0 on the lights in memory (count 0x23707c, ambient 0x237088, 0x1c-byte lights at 0x236f64).
std::int32_t light_level(Mem& m, const float* normal);
// 0xbdac4: a 15-bit colour lit by the lights for a face normal.
std::uint32_t shade_colour(Mem& m, const float* normal, std::uint32_t colour);
// 0xc0154: a 15-bit colour faded towards the fog colour (fog 0..0x10000), through the colour tables.
std::uint32_t fog_colour(Mem& m, std::int32_t fog, std::uint32_t colour);
// 0xb9bb0: the screen box of the drawn polygons grows to take in these corners (0x1c-byte records).
void grow_screen_box(Mem& m, std::uint32_t list, std::int32_t count);
// The fog amount for a distance (0 nearer than 0x2369a4, 0x10000 from 0x2369b0; scale 0x2369ac).
std::int32_t fog_level(Mem& m, float distance);

}  // namespace afu::space
