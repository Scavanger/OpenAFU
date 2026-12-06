// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/flight.h"

#include <cstring>

#include "afu/space/math3d.h"
#include "afu/space/stars.h"

namespace afu::space {

void engine_speed(Mem& m, std::uint32_t ship) {
  const std::uint32_t eng = m.r32(ship + 0x564);
  const std::uint32_t sys = m.r32(eng + 0x20);
  auto ratio = [&](std::uint32_t a, std::uint32_t b) {
    return double(std::int32_t(m.r32(sys + a))) / double(std::int32_t(m.r32(sys + b)));
  };
  auto dc = [&](std::uint32_t original) { return m.rd(m.g(original)); };
  const double p1 = double(std::int32_t(m.r32(eng + 0x6c))), p2 = double(std::int32_t(m.r32(eng + 0x88)));
  float s;
  if ((std::int32_t(m.r32(ship + 0x15)) >> 24) == 2) {
    const float f3 = float(ratio(0x11dc, 0x11e4) * dc(0xfc3e8));
    const float f4 = float(ratio(0x1278, 0x1280) * dc(0xfc3f0));
    const float f5 = float(ratio(0x1314, 0x131c) * dc(0xfc3f0));
    float g = float(ratio(0x144c, 0x1454) * dc(0xfc3f0));
    g = float(double(g) + double(m.rf(m.g(0xfc3f8))));
    g = float(p1 / dc(0xfc3fc) * double(g));
    float h = float(ratio(0x14e8, 0x14f0) * dc(0xfc404));
    h = float(p2 / dc(0xfc3fc) * double(h));
    const double total = (double(f3) + double(f4)) + double(f5);
    s = float((total * dc(0xfc40c)) * (double(g) + double(h)));
    if (1.0 <= double(s) || s != s) s = 1.0f;
    std::uint32_t bits;
    std::memcpy(&bits, &s, 4);
    if ((bits & 0x7fffffff) == 0 && !(0.0 >= total)) s = 0.15f;  // (jb: unordered too)
  } else {
    const float f3 = float(ratio(0x9f0, 0x9f8) * dc(0xfc414));
    const float f4 = float(ratio(0x954, 0x95c) * dc(0xfc41c));
    float g = float(ratio(0xb28, 0xb30) * dc(0xfc424));
    g = float(p1 / dc(0xfc42c) * double(g));
    float h = float(ratio(0xbc4, 0xbcc) * dc(0xfc434));
    h = float(p2 / dc(0xfc42c) * double(h));
    const double total = double(f3) + double(f4);
    s = float((total * dc(0xfc43c)) * (double(g) + double(h)));
    if (1.0 <= double(s) || s != s) s = 1.0f;
    std::uint32_t bits;
    std::memcpy(&bits, &s, 4);
    if ((bits & 0x7fffffff) == 0 && !(0.0 >= total)) s = 0.15f;  // (jb: unordered too)
  }
  m.wf(ship + 0x1a8, m.rf(ship + 0x1ac) * s);
}

bool push_speed_sample(Mem& m, std::uint32_t a, float limit, float push) {
  const float sum = float((((double(m.rf(a)) + double(m.rf(a + 4))) + double(m.rf(a + 8))) + double(push)) + double(push));
  m.w32(a + 8, m.r32(a + 4));  // memmove(a + 4, a, 8)
  m.w32(a + 4, m.r32(a));
  const float n = float(double(sum) / 5.0);  // 0xfc3cc
  const double d = double(n) - double(m.rf(a));
  const float ad = (0.0 >= d) ? float(-d) : float(d);
  const bool over = double(ad) > 20.0;  // 0xfc3d4 (float)
  float r;
  if (0.0 > double(push)) r = (-limit > n) ? -limit : n;
  else r = (limit >= n) ? n : limit;
  m.wf(a, r);
  return over;
}

void engine_load(Mem& m, std::uint32_t ship) {
  const float f = m.rf(ship + 0x194) / m.rf(ship + 0x1ac);
  const std::uint32_t sys = m.r32(m.r32(ship + 0x564) + 0x20);
  auto set = [&](std::uint32_t from, std::uint32_t to, double c) {
    m.w32(sys + to, std::uint32_t(truncate_to_int(double(std::int32_t(m.r32(sys + from))) * c * double(f))));
  };
  if ((std::int32_t(m.r32(ship + 0x15)) >> 24) == 2) {
    const double c = m.rd(m.g(0xfc3d8));
    set(0x11e4, 0x11f8, c);
    set(0x1280, 0x1294, c);
    set(0x131c, 0x1330, c);
  } else {
    set(0x9f8, 0xa0c, m.rd(m.g(0xfc3e0)));
  }
}

void apply_turn(Mem& m, std::uint32_t o) {
  if (m.r32(o + 0x18) == 0 && m.r32(o + 0x1c) == 0 && m.r32(o + 0x20) == 0) return;
  float r1[9], r2[9], mat[9];
  rotation_matrix(std::int32_t(m.r32(o + 0x18)), std::int32_t(m.r32(o + 0x1c)), std::int32_t(m.r32(o + 0x20)), r1);
  rotation_matrix(std::int32_t(m.r32(o + 0x24)), std::int32_t(m.r32(o + 0x28)), std::int32_t(m.r32(o + 0x2c)), r2);
  multiply(mat, r1, r2);
  std::int32_t a[3];
  angles_of_turn(m, mat, m.g(0x167d8c), a);
  m.w32(o + 0x24, std::uint32_t(a[0]));
  m.w32(o + 0x28, std::uint32_t(a[1]));
  m.w32(o + 0x2c, std::uint32_t(a[2]));
}

}  // namespace afu::space
