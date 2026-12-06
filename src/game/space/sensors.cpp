// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/sensors.h"

#include "afu/space/math3d.h"
#include "afu/space/stars.h"

namespace afu::space {

namespace {
std::int32_t ri(Mem& m, std::uint32_t a) { return std::int32_t(m.r32(a)); }
void wi(Mem& m, std::uint32_t a, std::int32_t v) { m.w32(a, std::uint32_t(v)); }
}  // namespace

std::int32_t sensor_efficiency(Mem& m, std::uint32_t record) {
  if (record == 0) record = m.r32(m.g(0x1896a8));
  const std::uint32_t s = m.r32(record + 0x20);
  std::int32_t working = 0, whole = 0;
  for (std::uint32_t k = 0; k < 5; ++k) {
    working += ri(m, s + 0x510 + k * 0x9c);
    whole += ri(m, s + 0x518 + k * 0x9c);
  }
  if (working == 0) return 0;
  return truncate_to_int(double(working) / double(whole) * m.rd(m.g(0xf81c3)));
}

void erase_sensor_marks(Mem& m, std::uint32_t ships, std::uint32_t count) {
  for (std::uint32_t k = 0; k < count; ++k) {
    const std::uint32_t s = m.r32(ships + 4 * k);
    if (m.r8(s + 0x7a4) == 0) continue;
    if (m.r8(s + 0x711) != 0) {
      const std::int32_t r = ri(m, m.g(0x167b04));
      vline(m, m.r32(s + 0x71c), std::uint32_t(ri(m, s + 0x720) + r), m.r32(s + 0x728), 0x82);
      const std::int32_t x = ri(m, s + 0x71c), y = ri(m, s + 0x720);
      clear_rows(m, x - r, y - r, x + r, y + r, 0x82);
    }
    m.w8(s + 0x711, 0);
  }
}

void sensor_grid(Mem& m, std::uint32_t ships, std::uint32_t count) {
  erase_sensor_marks(m, ships, count);
  clear_rows(m, 0x51, 0x1c, 0x111, 0xdc, 0x82);
  const std::uint32_t floor = m.g(0x2110d0);
  for (std::uint32_t k = 0; m.r32(floor + 8 + k * 0xc) != 0; ++k)
    hline(m, m.r32(floor + 8 + k * 0xc), m.r32(floor + k * 0xc), m.r32(floor + 4 + k * 0xc), 0x82);
  for (std::uint32_t k = 0; k < 0x1a4; ++k) m.w8(floor + k, 0);
  const std::int32_t step = ri(m, m.g(0x167aec));
  const std::int32_t lines = 0xc1 / step;
  float now[3];
  m.rfv(m.r32(m.r32(m.g(0x211380)) + 0xc) + 0x12c, now, 3);
  const std::uint32_t last = m.g(0x2110b8), moved = m.g(0x2110c4), scroll = m.g(0x211280);
  for (std::uint32_t k = 0; k < 3; ++k) m.wf(moved + 4 * k, m.rf(last + 4 * k) - now[k]);
  const double k1c4 = m.rd(m.g(0xfc1c4));
  m.wf(scroll, float(double(m.rf(scroll)) - double(m.rf(moved)) * k1c4 * double(step)));
  m.wf(scroll + 4, float(double(m.rf(scroll + 4)) - double(m.rf(moved + 8)) * k1c4 * double(step)));
  m.wf(scroll + 8, float(double(m.rf(scroll + 8)) - double(m.rf(moved + 4)) / m.rd(m.g(0xfc1cc)) * double(step)));
  for (std::uint32_t k = 0; k < 3; ++k) {
    const std::uint32_t a = scroll + 4 * k;
    while (!(double(step) >= double(m.rf(a)))) m.wf(a, float(double(m.rf(a)) - double(step)));
    while (0.0 > double(m.rf(a))) m.wf(a, float(double(step) + double(m.rf(a))));
  }
  for (std::uint32_t k = 0; k < 3; ++k) wi(m, m.g(0x21128c) + 4 * k, truncate_to_int(m.rf(scroll + 4 * k)));
  for (std::uint32_t i = 0; i < std::uint32_t(lines); ++i) {
    vline(m, std::uint32_t(std::int32_t(i) * step + 0x51 + ri(m, m.g(0x21128c))), 0x1c, 0xdc, 0x83);
    hline(m, std::uint32_t(std::int32_t(i) * step + 0x1c + ri(m, m.g(0x211290))), 0x51, 0x111, 0x83);
  }
  std::uint32_t n = 0;
  for (std::uint32_t i = 0; i < std::uint32_t(lines >> 1); ++i) {
    std::int32_t y = std::int32_t(i) * (step >> 1) + (ri(m, m.g(0x211294)) >> 1);
    const std::int32_t slant = truncate_to_int(double(y) * m.rd(m.g(0xfc1d4)));
    y += 0xdc;
    if (y < 0xdd) continue;
    if (y > 0x10a) break;
    wi(m, floor + n * 0xc, 0x53 - slant);
    wi(m, floor + 4 + n * 0xc, 0x10e - slant);
    wi(m, floor + 8 + n * 0xc, y);
    hline(m, m.r32(floor + 8 + n * 0xc), m.r32(floor + n * 0xc), m.r32(floor + 4 + n * 0xc), 0x83);
    if (++n >= 0x23) break;
  }
  m.w32(floor + 8 + n * 0xc, 0);
  m.w32(floor + n * 0xc, 0);
  m.w32(floor + 4 + n * 0xc, 0);
  vline(m, 0x51, 0x1c, 0xdc, 0x83);
  vline(m, 0x111, 0x1c, 0xdc, 0x83);
  hline(m, 0x1c, 0x51, 0x111, 0x83);
  hline(m, 0xdc, 0x51, 0x111, 0x83);
  draw_line(m, 0x50, 0xdd, 6, 0x10a, 0x83);
  draw_line(m, 0xc6, 0x10a, 0x110, 0xdd, 0x83);
  draw_line(m, 5, 0x4a, 0x50, 0x1d, 0x83);
  mark_dirty_rows(m, 4, 0x17, 0x111, 0x10b);
  for (std::uint32_t k = 0; k < 3; ++k) m.wf(last + 4 * k, now[k]);
}

}  // namespace afu::space
