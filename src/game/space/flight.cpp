// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/flight.h"

#include <cstring>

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

}  // namespace afu::space
