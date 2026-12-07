// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/sensors.h"
#include "afu/space/gfx.h"

#include "afu/space/flight.h"
#include "afu/space/math3d.h"
#include "afu/space/stars.h"
#include "afu/space/weapons.h"

namespace afu::space {

namespace {
std::int32_t ri(Mem& m, std::uint32_t a) { return std::int32_t(m.r32(a)); }
void wi(Mem& m, std::uint32_t a, std::int32_t v) { m.w32(a, std::uint32_t(v)); }
}  // namespace

namespace {
// A position relative to the player's on the sensor display (0x89c4b and others): within range
// on all three axes (as the original compares: range >= |d|), and the screen place.
struct SensorPoint {
  bool near = false;
  std::int32_t x = 0, y = 0, floor = 0;
};
SensorPoint sensor_point(Mem& m, float dx, float dy, float dz) {
  SensorPoint p;
  const std::int32_t range = ri(m, m.g(0x167ae8)) >> 1;
  auto mag = [](float v) { return 0.0f >= v ? -v : v; };
  if (!(double(range) >= double(mag(dz))) || !(double(range) >= double(mag(dx))) || !(double(range) >= double(mag(dy))))
    return p;
  p.near = true;
  auto k = [&](std::uint32_t a) { return double(m.rf(m.g(a))); };
  const std::int32_t a = truncate_to_int((double(range) + double(dz)) / k(0x167af4));
  const std::int32_t b = truncate_to_int(double(dy) / k(0x167af8));
  const std::int32_t c = truncate_to_int(double(dy) / k(0x167afc));
  const std::int32_t d = truncate_to_int(double(dx) / k(0x167af0));
  p.x = d + b + 0x8d;
  p.y = 0xf2 - (c + a);
  p.floor = 0xf2 - c;
  return p;
}
SensorPoint sensor_point_of(Mem& m, std::uint32_t position) {
  const std::uint32_t last = m.g(0x2110b8);
  return sensor_point(m, m.rf(position) - m.rf(last), m.rf(position + 4) - m.rf(last + 4), m.rf(position + 8) - m.rf(last + 8));
}
bool on_panel(Mem& m, const SensorPoint& p) {
  return p.x >= 0xc && p.x <= 0x133 && p.y >= 0x1e && 0x120 - 2 * ri(m, m.g(0x167b04)) >= p.y;
}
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

void sensor_positions(Mem& m, std::uint32_t ships, std::uint32_t count) {
  for (std::uint32_t k = 0; k < count; ++k) {
    const std::uint32_t s = m.r32(ships + 4 * k);
    const SensorPoint p = sensor_point_of(m, s + 0x12c);
    if (!p.near || heavy_impact(m, s)) {
      m.w8(s + 0x7a4, 0);
      continue;
    }
    wi(m, s + 0x71c, p.x);
    wi(m, s + 0x724, p.x);
    wi(m, s + 0x720, p.y);
    wi(m, s + 0x728, p.floor);
    const std::int32_t r2 = 2 * ri(m, m.g(0x167b04));
    const bool shows = on_panel(m, p) && p.floor >= 0x1e && p.floor <= 0x120 && p.floor - r2 >= p.y;
    m.w8(s + 0x7a4, shows ? 1 : 0);
  }
}

void sensor_trail(Mem& m, std::uint32_t ship, std::uint32_t history, std::uint8_t colour) {
  const std::uint32_t dots = ship + 0x768;
  auto nonzero = [](float v) { return !(v == 0.0f || v != v); };
  for (std::uint32_t k = 0; k < 5; ++k) {
    put_pixel(m, ri(m, dots + 8 * k), ri(m, dots + 8 * k + 4), 0x82);
    const std::uint32_t h = history + 0xc * k;
    if (!nonzero(m.rf(h)) && !nonzero(m.rf(h + 4))) continue;
    const SensorPoint p = sensor_point_of(m, h);
    if (!p.near || !on_panel(m, p)) continue;
    put_pixel(m, p.x, p.y, colour);
    wi(m, dots + 8 * k, p.x);
    wi(m, dots + 8 * k + 4, p.y);
  }
  const std::uint32_t line = ship + 0x790, pos = ship + 0x12c;
  auto erase = [&] {
    if (m.r32(line) != 0) draw_line(m, m.r32(line), m.r32(line + 4), m.r32(line + 8), m.r32(line + 0xc), 0x82);
  };
  const double ahead = double(m.rf(ship + 0x194)) * double(m.rf(m.g(0xfc1e4)));
  const float reach = float(ahead > m.rd(m.g(0xfc1e8)) ? ahead : 200.0);
  float v[3];
  vector_along(v, reach, ri(m, pos + 0x24), ri(m, pos + 0x28));
  const std::uint32_t last = m.g(0x2110b8);
  const SensorPoint end = sensor_point(m, float(double(m.rf(pos)) + double(v[0]) - double(m.rf(last))),
                                       float(double(m.rf(pos + 4)) + double(v[1]) - double(m.rf(last + 4))),
                                       float(double(m.rf(pos + 8)) + double(v[2]) - double(m.rf(last + 8))));
  if (!end.near) {
    erase();
    return;
  }
  const SensorPoint here = sensor_point_of(m, pos);
  if (!here.near || !on_panel(m, end)) {
    erase();
    return;
  }
  erase();
  draw_line(m, std::uint32_t(here.x), std::uint32_t(here.y), std::uint32_t(end.x), std::uint32_t(end.y), 0x85);
  put_pixel(m, end.x, end.y, colour);
  wi(m, line, here.x);
  wi(m, line + 4, here.y);
  wi(m, line + 8, end.x);
  wi(m, line + 0xc, end.y);
}

void sensor_marks(Mem& m, std::uint32_t ships, std::uint32_t count) {
  auto clock = [&] { return ri(m, m.g(0x159554)); };
  const std::uint32_t blink_at = m.g(0x210f24);
  {
    std::int32_t gap;
    if (ri(m, blink_at) - clock() > 0) gap = ri(m, blink_at) - clock();
    else gap = -(ri(m, blink_at) - clock());
    if (gap > 0x110d) wi(m, blink_at, clock());
  }
  for (std::uint32_t k = 0; k < count; ++k) {
    const std::uint32_t s = m.r32(ships + 4 * k);
    if (m.r8(s + 0x7a4) == 0) continue;
    auto r = [&] { return ri(m, m.g(0x167b04)); };
    auto x = [&] { return ri(m, s + 0x71c); };
    auto y = [&] { return ri(m, s + 0x720); };
    if (s == m.r32(m.r32(m.g(0x211380)) + 4)) {
      const std::uint32_t colour = m.r8(m.g(0x167ae5)) != 0 ? m.r32(s + 0x714) : 0x85;
      vline(m, m.r32(s + 0x71c), std::uint32_t(y() + r()), m.r32(s + 0x728), std::uint8_t(colour));
      clear_rows(m, x() - r(), y() - r(), x() + r(), y() + r(), std::uint8_t(colour));
    } else {
      const std::uint8_t box = std::uint8_t(m.r32(s + 0x714));
      vline(m, m.r32(s + 0x71c), std::uint32_t(y() + r()), m.r32(s + 0x728), std::uint8_t(m.r32(s + 0x718)));
      vline(m, std::uint32_t(x() - r()), std::uint32_t(y() - r()), std::uint32_t(y() + r()), box);
      vline(m, std::uint32_t(x() + r()), std::uint32_t(y() - r()), std::uint32_t(y() + r()), box);
      hline(m, std::uint32_t(y() - r()), std::uint32_t(x() - r()), std::uint32_t(x() + r()), box);
      hline(m, std::uint32_t(y() + r()), std::uint32_t(x() - r()), std::uint32_t(x() + r()), box);
    }
    mark_dirty_rows(m, x() - r(), y() - r(), x() + r(), ri(m, s + 0x728));
    m.w8(s + 0x711, 1);
    sensor_trail(m, s, s + 0x72c, m.r8(s + 0x714));
    if (ri(m, s + 0x7b0) < clock()) {
      for (std::uint32_t b = 0; b < 0x30; b += 4) m.w32(s + 0x72c + b, m.r32(s + 0x738 + b));
      m.wf(s + 0x75c, m.rf(s + 0x12c));
      m.wf(s + 0x760, m.rf(s + 0x130));
      m.wf(s + 0x764, m.rf(s + 0x134));
      wi(m, s + 0x7b0, clock() + 0x123);
    }
  }
  if (clock() > ri(m, blink_at)) {
    m.w8(m.g(0x167ae5), m.r8(m.g(0x167ae5)) ^ 1);
    wi(m, blink_at, clock() + 0x48);
  }
}

void sensor_torpedoes(Mem& m) {
  const std::uint32_t dots = m.g(0x210f28);
  for (std::uint32_t k = 0; k < 100; ++k) {
    const std::uint32_t d = dots + 4 * k;
    if (m.r32(d) != 0) put_pixel(m, ri(m, d) >> 16, std::int32_t(m.r32(d) & 0xffff), 0x82);
    const std::uint32_t t = m.r32(m.g(0x210e98)) + k * 0x58;
    if (m.r8(t + 1) == 0) {
      m.w32(d, 0);
      continue;
    }
    const SensorPoint p = sensor_point_of(m, t + 0x24);
    if (!p.near || !on_panel(m, p)) {
      m.w32(d, 0);
      continue;
    }
    put_pixel(m, p.x, p.y, 0xa4);
    m.w32(d, std::uint32_t(p.x) << 16 | (std::uint32_t(p.y) & 0xffff));
  }
}

void sensor_display(Mem& m, Fallback& fallback) {
  auto clock = [&] { return ri(m, m.g(0x159554)); };
  const std::uint32_t list = m.r32(m.g(0x211380));
  const std::uint32_t ships = list + 0x10, count = m.r32(list);
  const std::uint32_t next = m.g(0x210f20), eff = m.g(0x167ae0);
  {
    std::int32_t gap;
    if (ri(m, next) - clock() > 0) gap = ri(m, next) - clock();
    else gap = -(ri(m, next) - clock());
    if (gap > 0xb5e) wi(m, next, clock());
  }
  if (ri(m, next) < clock()) {
    wi(m, eff, sensor_efficiency(m, 0));
    if (ri(m, eff) > 0x4b) wi(m, eff, 100);
    else if (ri(m, eff) < 0xf) wi(m, eff, 0);
    const std::uint32_t player = m.r32(m.r32(m.g(0x211380)) + 0xc);
    if (ri(m, eff) < 0x28) {
      if (ri(m, eff) < 0x1e && m.r8(m.g(0x210d60)) != 0) {
        m.w8(m.g(0x210d60), 0);
        weapons_lock(m, fallback, m.r8(m.g(0x210d60)) != 0, 0);  // 0x794f3 (clearing: no frame needed)
      }
      wi(m, m.g(0x167f94), 0);
      m.w8(m.g(0x167f91), 0);
      m.w8(m.g(0x167ae4), 0);
      if (ri(m, eff) == 0) m.w8(m.r32(m.r32(m.g(0x211380)) + 0xc) + 0x2a, m.r8(m.r32(m.r32(m.g(0x211380)) + 0xc) + 0x2a) | 0x80);
      else m.w8(m.r32(m.r32(m.g(0x211380)) + 0xc) + 0x2b, m.r8(m.r32(m.r32(m.g(0x211380)) + 0xc) + 0x2b) | 1);
    } else {
      m.w8(player + 0x2a, m.r8(player + 0x2a) & 0x7f);
      m.w8(player + 0x2b, m.r8(player + 0x2b) & 0xfe);
      wi(m, m.g(0x167f94), 1);
      m.w8(m.g(0x167ae4), 1);
    }
    wi(m, next, clock() + 0xb5e);
  }
  sensor_grid(m, ships, count);
  if (m.r8(m.g(0x167ae4)) != 0 || std::int32_t(random_below(m, 100)) < ri(m, eff)) {
    sensor_positions(m, ships, count);
    sensor_marks(m, ships, count);
    sensor_torpedoes(m);
  }
}

void sensor_zoom(Mem& m, bool in) {
  const std::int32_t step = std::int32_t(m.r32(m.g(0x167aec)));
  if (in ? !(step > 4) : !(step < 0x40)) return;
  const std::uint32_t ships = m.r32(m.g(0x211380));
  if (m.r8(m.r32(m.g(0x1896a4)) + 0x74) != 0) {
    sensor_grid(m, ships + 0x10, m.r32(ships));         // 0x897a2
    erase_sensor_marks(m, ships + 0x10, m.r32(ships));  // 0x8a4a4
  }
  const float scale = in ? 2.0f : 0.5f;
  m.wf(m.g(0x167b00), scale);
  m.w32(m.g(0x167ae8), std::uint32_t(truncate_to_int(double(std::int32_t(m.r32(m.g(0x167ae8)))) * double(scale))));
  m.w32(m.g(0x167aec), std::uint32_t(truncate_to_int(double(std::int32_t(m.r32(m.g(0x167aec)))) * (1.0 / double(scale)))));
  for (std::uint32_t a : {0x167af0u, 0x167af4u, 0x167af8u, 0x167afcu}) m.wf(m.g(a), float(double(scale) * double(m.rf(m.g(a)))));
  m.w32(m.g(0x167b04), m.r32(m.g(0x167b04)) + (in ? 0xffffffffu : 1u));
  for (std::uint32_t i = 0; i < m.r32(ships); ++i) {
    const std::uint32_t ship = m.r32(ships + 0x10 + 4 * i), dots = ship + 0x768;
    for (std::uint32_t k = 0; k < 5; ++k)
      put_pixel(m, std::int32_t(m.r32(dots + 8 * k)), std::int32_t(m.r32(dots + 8 * k + 4)), 0x82);  // 0x3508c
    if (m.r32(dots + 0x28) != 0)
      draw_line(m, m.r32(dots + 0x28), m.r32(dots + 0x2c), m.r32(dots + 0x30), m.r32(dots + 0x34), 0x82);  // 0x34e62
    for (std::uint32_t k = 0; k < 0x3c; ++k) m.w8(ship + 0x72c + k, 0);  // b1560
    for (std::uint32_t k = 0; k < 0x3c; ++k) m.w8(ship + 0x768 + k, 0);
  }
  m.wf(m.g(0x167ee4), float(double(m.rf(m.g(0x167ee4))) + double(m.rf(m.g(in ? 0xfc1dc : 0xfc1e0)))));
}

void target_arrow(Mem& m, Fallback& fallback) {
  const std::uint32_t ships = m.r32(m.g(0x211380));
  if (m.r32(ships + 4) == 0 || m.r8(m.g(0x167f91)) == 0) return;
  const std::uint32_t p = m.r32(ships + 0xc) + 0x12c, e = m.r32(ships + 4) + 0x12c;
  float d[3] = {m.rf(e) - m.rf(p), m.rf(p + 8) - m.rf(e + 8), m.rf(e + 4) - m.rf(p + 4)};
  float mat[9], r[3];
  inverse_rotation_matrix(std::int32_t(m.r32(p + 0x24)), std::int32_t(m.r32(p + 0x28)), std::int32_t(m.r32(p + 0x2c)), mat);
  transform(r, d, mat);
  d[0] = r[0];
  d[2] = r[2];
  d[1] = 0.0f;
  std::int32_t across = angle_of(r[0], r[2]);
  if (across > 0x2000) across -= 0x4000;
  std::int32_t up = angle_of(-r[1], length(d));
  if (up > 0x2000) up -= 0x4000;
  up = -up;
  const std::int32_t hw = (std::int32_t(m.r32(m.g(0x16839c))) >> 1) - 6, hh = (std::int32_t(m.r32(m.g(0x1683a0))) >> 1) - 6;
  const bool side = across > 0xa80 || across < -0xa80;
  if (up == 0 || across == 0) return;
  std::int32_t x, y, arrow;
  if (!side) {
    arrow = up > 0 ? 0x87 : 0x82;
    y = up > 0 ? hh : -hh;
    x = (hh * across) / (up > 0 ? up : -up);
  } else {
    arrow = across > 0 ? 0x85 : 0x84;
    x = across > 0 ? hw : -hw;
    y = (hw * up) / (across > 0 ? across : -across);
  }
  x = x < hw ? x : hw;
  x = -hw < x ? x : -hw;
  y = y < hh ? y : hh;
  y = -hh < y ? y : -hh;
  x += std::int32_t(m.r32(m.g(0x16838c)) + m.r32(m.g(0x168394))) >> 1;
  y += std::int32_t(m.r32(m.g(0x168390)) + m.r32(m.g(0x168398))) >> 1;
  draw_sprite(m, std::uint32_t(x), std::uint32_t(y), m.r32(m.r32(m.r32(m.g(0x1896a4)) + 0xc) + std::uint32_t(arrow) * 4));
}

}  // namespace afu::space
