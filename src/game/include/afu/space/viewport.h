// SPDX-License-Identifier: GPL-3.0-or-later
// The 3D view's size and projection (the 3D library's view set-up 0xb9504..0xb9b73, 0xbcc68,
// 0x9a6cf) and the space screen's full / panelled view switch (0x79bf4, the Insert key).
#pragma once

#include <cstdint>

#include "afu/space/mem.h"
#include "afu/space/pipeline.h"

namespace afu::space {

// 0xb7ee8: a 1/0x4000-turn angle as a float of radians ([0x101c78] per unit).
float angle_radians(Mem& m, std::int32_t angle);
// 0xb9504: the view's derived rows, columns and offsets (0x211ec4..0x211f20) from its rectangle,
// width rounded down to 16 and height to 4, halved at the double-pixel detail levels ([0x16cad0]).
void view_layout(Mem& m);
// 0xb99b4(fov): the projection for a field of view (1/0x4000 turns; tan through the FPU's fptan).
void view_projection(Mem& m, std::int32_t fov);
// 0xb9744(x0, y0, x1, y1, cx, cy (fractions of the screen view), fov): the view rectangle.
void view_rectangle(Mem& m, float x0, float y0, float x1, float y1, float cx, float cy, std::int32_t fov);
// 0xb966c(level): the detail level and the layout and projection again.
void view_detail(Mem& m, std::uint32_t level);
// 0xbcc68: the depth buffer (re)allocated for the screen view (0x9a7bf / 0x9a789 by fallback);
// 1 when it cannot be.
std::uint32_t depth_buffer(Mem& m, Fallback& fallback);
// 0x9a6cf: the screen view from the space screen's view globals (0x16839c..0x1683a4); a failed
// depth buffer is fatal (0x9a6a0).
void screen_view(Mem& m, Fallback& fallback);
// 0x7a4f4(name): a full-screen picture resource (palette 0x14874, pixels to the back buffer).
void load_screen_picture(Mem& m, Fallback& fallback, std::uint32_t name);
// 0x79bf4: the 3D view between full screen and the panelled layout (byte [0x1896a4]+0x74).
void toggle_view(Mem& m, Fallback& fallback);

}  // namespace afu::space
