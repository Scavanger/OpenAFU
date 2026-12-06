// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/view3d.h"

namespace afu::space {

namespace {
// 0xb6dca + fistp: the Watcom chop (towards zero) to a 32-bit integer
std::int32_t chop(double d) { return std::int32_t(d); }
}  // namespace

void project_vertex(const View3D& v, ProjVertex& p) {
  p.clip = 0;
  p.sy = -1;
  p.sx = p.sy;
  const double z = p.z;
  if (1.0 > z) {
    p.clip |= 1;
    return;
  }
  const double x = p.x;
  if (x < z * v.left_slope) p.clip |= 2;
  else if (z * v.right_slope < x) p.clip |= 4;
  else {
    const double y = p.y;
    if (y < z * v.top_slope) p.clip |= 8;
    else if (z * v.bottom_slope < y) p.clip |= 0x10;
  }
  if (p.clip) return;
  const double inv = 1.0 / z;
  p.depth = chop(inv * v.depth_scale);
  if (p.depth > 0xfffff) p.depth = 0xfffff;
  p.sx = chop(double(p.x) * v.x_scale * inv + v.half + double(v.centre_x));
  if (p.sx < v.min_x) p.clip |= 0x20;
  else if (p.sx > v.max_x) p.clip |= 0x40;
  p.sy = chop(double(p.y) * v.y_scale * inv + v.half + double(v.centre_y));
  if (p.sy < v.min_y) {
    p.clip |= 0x80;
    return;
  }
  if (p.sy > v.max_y) p.clip |= 0x100;
}

}  // namespace afu::space
