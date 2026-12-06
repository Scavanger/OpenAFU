// SPDX-License-Identifier: GPL-3.0-or-later
// The 3D library's view (globals 0x211e64..0x211f18, 0x1024c4..) and its projected vertex.
#pragma once
#include <cstdint>

namespace afu::space {

// The view the 3D library projects into (the original keeps these as globals).
struct View3D {
  double left_slope = 0;    // 0x211e6c: x < z·this is left of the view
  double right_slope = 0;   // 0x211e64: x > z·this is right of it
  double top_slope = 0;     // 0x211e84: y < z·this
  double bottom_slope = 0;  // 0x211e8c: y > z·this
  double depth_scale = 0;   // 0x1024c4: the depth value = (1/z)·this
  double x_scale = 0;       // 0x211e74
  double y_scale = 0;       // 0x211e7c
  double half = 0;          // 0x1024cc (added before the centre)
  std::int32_t centre_x = 0, centre_y = 0;  // 0x211ecc, 0x211ec8
  std::int32_t min_x = 0, max_x = 0;        // 0x211efc, 0x211ee0
  std::int32_t min_y = 0, max_y = 0;        // 0x211f18, 0x211edc
};

// A vertex in view space with its projection (the original's 0x1c-byte record).
struct ProjVertex {
  std::int32_t sx = 0, sy = 0;   // +0, +4: on the screen (-1 until projected)
  std::int32_t depth = 0;        // +8: (1/z)·depth_scale, at most 0xfffff
  float x = 0, y = 0, z = 0;     // +0xc, +0x10, +0x14
  std::uint32_t clip = 0;        // +0x18: 1 near, 2 left, 4 right, 8 top, 0x10 bottom (not projected);
                                 // 0x20 / 0x40 left / right of the screen, 0x80 / 0x100 above / below
};

// 0xc87b8: clip codes against the view, and when inside, the screen position and depth.
// (depth is only written when the vertex is inside the view; sx, sy are set to -1 first)
void project_vertex(const View3D& v, ProjVertex& p);

}  // namespace afu::space
