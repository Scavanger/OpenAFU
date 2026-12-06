// SPDX-License-Identifier: GPL-3.0-or-later
// The native combat code (afu/space) on the original game's memory, checked against the original by
// the shadow harness function by function.
#include <cstring>

#include "afu/dos/natives_script.h"
#include "afu/space/view3d.h"

namespace afu::dos {

namespace {

double rd_double(NativeCall& c, uint32_t original) {
  const uint64_t v = uint64_t(c.mem.r32(c.at(original))) | uint64_t(c.mem.r32(c.at(original) + 4)) << 32;
  double d;
  std::memcpy(&d, &v, 8);
  return d;
}
float rd_float(NativeCall& c, uint32_t guest) {
  const uint32_t v = c.mem.r32(guest);
  float f;
  std::memcpy(&f, &v, 4);
  return f;
}
int32_t rd_int(NativeCall& c, uint32_t original) { return int32_t(c.mem.r32(c.at(original))); }

space::View3D view_of(NativeCall& c) {
  space::View3D v;
  v.left_slope = rd_double(c, 0x211e6c);
  v.right_slope = rd_double(c, 0x211e64);
  v.top_slope = rd_double(c, 0x211e84);
  v.bottom_slope = rd_double(c, 0x211e8c);
  v.depth_scale = rd_double(c, 0x1024c4);
  v.x_scale = rd_double(c, 0x211e74);
  v.y_scale = rd_double(c, 0x211e7c);
  v.half = rd_double(c, 0x1024cc);
  v.centre_x = rd_int(c, 0x211ecc);
  v.centre_y = rd_int(c, 0x211ec8);
  v.min_x = rd_int(c, 0x211efc);
  v.max_x = rd_int(c, 0x211ee0);
  v.min_y = rd_int(c, 0x211f18);
  v.max_y = rd_int(c, 0x211edc);
  return v;
}

}  // namespace

uint64_t native_project_vertex(NativeCall& c) {  // 0xc87b8 (cdecl: vertex)
  const uint32_t a = c.arg(0);
  space::ProjVertex p;
  p.x = rd_float(c, a + 0xc);
  p.y = rd_float(c, a + 0x10);
  p.z = rd_float(c, a + 0x14);
  p.depth = int32_t(c.mem.r32(a + 8));
  const int32_t depth_before = p.depth;
  space::project_vertex(view_of(c), p);
  c.mem.w32(a + 0x18, p.clip);
  c.mem.w32(a + 4, uint32_t(p.sy));
  c.mem.w32(a, uint32_t(p.sx));
  if (p.depth != depth_before) c.mem.w32(a + 8, uint32_t(p.depth));
  return 0;
}

}  // namespace afu::dos
