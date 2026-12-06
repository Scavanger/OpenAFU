// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/panels.h"

#include "afu/space/math3d.h"
#include "afu/space/stars.h"

namespace afu::space {

void weapon_readouts(Mem& m, Fallback& fallback, std::int32_t shown) {
  auto panel = [&] { return m.r32(m.r32(m.g(0x1896a4)) + 0x88); };
  if (shown != 1) {
    m.w32(panel() + 0x120, m.r32(m.r32(panel() + 0x14c) + 0x30));
    m.w32(panel() + 0x150, m.r32(m.r32(panel() + 0x17c) + 0x30));
    return;
  }
  struct Readout {
    std::uint32_t widget, last, format, y0, y1;
  };
  static const Readout kReadouts[2] = {{0x120, 0x210e50, 0xfbcf0, 0x164, 0x178}, {0x150, 0x210e54, 0xfbcf3, 0x19e, 0x1b2}};
  for (const Readout& r : kReadouts) {
    const std::uint32_t w = panel() + r.widget;
    const std::uint32_t system = m.r32(w + 0x2c);
    m.w32(w, m.r32(system + 0x30));
    if (m.r32(system + 0x30) != m.r32(m.g(r.last))) fallback.call(0x3228c, {w});
    m.w32(m.g(r.last), m.r32(system + 0x30));
    fallback.call(0xb0b03, {m.g(0x210e58), m.g(r.format), m.r32(w + 4)});
    clear_rows(m, 0x10c, std::int32_t(r.y0), 0x122, std::int32_t(r.y1), 0);
    mark_dirty_rows(m, 0x10c, std::int32_t(r.y0), 0x122, std::int32_t(r.y1));
    fallback.call(0x328f5, {0x10c, r.y0, m.g(0x210e58)});
  }
}

void system_gauges(Mem& m, Fallback& fallback, bool reset) {
  for (std::uint32_t k = 0; k < 6; ++k) {
    const std::uint32_t g = m.r32(m.r32(m.g(0x1896a4)) + 0x88) + k * 0x30;
    const std::uint32_t system = m.r32(g + 0x2c);
    const std::uint32_t value = m.g(0x210e60) + 4 * k, percent = m.g(0x210e78) + 4 * k;
    auto label = [&] { return m.r32(m.r32(m.g(0x1896a4)) + 0x84) + (k + 10) * 0x14; };
    if (reset) {
      m.w32(value, m.r32(system + 0x30));
      m.w32(g, std::uint32_t(truncate_to_int(double(std::int32_t(m.r32(system + 0x30))) / double(std::int32_t(m.r32(system + 0x38))) * m.rd(m.g(0xfbf35)))));
      m.w32(percent, m.r32(g));
      fallback.call(0xb0b03, {m.r32(label() + 0x10), m.g(0xfbf2e), m.r32(g)});
      continue;
    }
    if (m.r32(system + 0x30) == m.r32(value) && m.r32(g) == m.r32(percent)) continue;
    m.w32(g, std::uint32_t(truncate_to_int(double(std::int32_t(m.r32(system + 0x30))) / double(std::int32_t(m.r32(system + 0x38))) * m.rd(m.g(0xfbf44)))));
    m.w32(value, m.r32(system + 0x30));
    m.w32(percent, m.r32(g));
    fallback.call(0xb0b03, {m.r32(label() + 0x10), m.g(0xfbf3d), m.r32(g)});
    fallback.call(0x318a5, {label()});
    fallback.call(0x3228c, {g});
  }
}

}  // namespace afu::space
