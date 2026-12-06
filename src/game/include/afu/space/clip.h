// SPDX-License-Identifier: GPL-3.0-or-later
// 0xc8fb8 and its clippers (0xc92ec..0xcb5ff): a polygon clipped against the view in 3D (near,
// left, right, top, bottom, on the view-space corners) and then against the screen edges (on the
// screen corners), with the corner attributes interpolated for the polygon's style.
#pragma once
#include <cstdint>

#include "afu/space/mem.h"

namespace afu::space {

// The polygon in 0x26184c (screen corners, 0x1c bytes) and 0x261dc4 (view corners, 0x10 bytes),
// each closed by a copy of its first corner. Returns the clipped screen corner list (0: nothing
// left) and its corner count.
std::uint32_t clip_polygon(Mem& m, std::uint32_t style, std::int32_t& count);

}  // namespace afu::space
