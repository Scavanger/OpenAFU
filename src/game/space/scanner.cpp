// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/scanner.h"

#include <cstring>

#include "afu/space/flight.h"
#include "afu/space/math3d.h"
#include "afu/space/stars.h"
#include "afu/space/weapons.h"

namespace afu::space {

namespace {
std::int32_t ri(Mem& m, std::uint32_t a) { return std::int32_t(m.r32(a)); }
std::uint32_t lights(Mem& m) { return m.r32(m.r32(m.g(0x1896a4)) + 0x94); }
// A double as the two stack dwords it takes as a variadic argument.
void split(double v, std::uint32_t& lo, std::uint32_t& hi) {
  std::uint64_t b;
  std::memcpy(&b, &v, 8);
  lo = std::uint32_t(b);
  hi = std::uint32_t(b >> 32);
}
}  // namespace

float degrees(Mem& m, std::int32_t angle) { return float(double(angle) * m.rd(m.g(0x101c80))); }

void text_box(Mem& m, Fallback& fallback, std::uint32_t box, std::uint32_t text, std::uint32_t colour) {
  clear_rows(m, ri(m, box) + 1, ri(m, box + 4) + 1, ri(m, box + 8), ri(m, box + 0xc), std::uint8_t(colour));
  if (text != 0) fallback.call(0x33e04, {m.r32(box) + 1, m.r32(box + 4) + 2, text});
  mark_dirty_rows(m, ri(m, box) + 1, ri(m, box + 4) + 2, ri(m, box + 8) + 1, ri(m, box + 0xc) + 2);
}

void number_box(Mem& m, Fallback& fallback, std::uint32_t box, std::int32_t value, std::uint32_t colour) {
  fallback.call(0xb0b03, {m.r32(box + 0x10), m.g(0xfc7b3), std::uint32_t(value)});  // "%d"
  clear_rows(m, ri(m, box) + 1, ri(m, box + 4) + 1, ri(m, box + 8), ri(m, box + 0xc), std::uint8_t(colour));
  if (m.r32(box + 0x10) != 0) fallback.call(0x33e04, {m.r32(box) + 1, m.r32(box + 4) + 2, m.r32(box + 0x10)});
  mark_dirty_rows(m, ri(m, box) + 1, ri(m, box + 4) + 2, ri(m, box + 8) + 1, ri(m, box + 0xc) + 2);
}

std::uint32_t shield_facing(Mem& m, Fallback& fallback) {
  const std::uint32_t list = m.r32(m.g(0x211380));
  const std::uint32_t target = m.r32(list + 4) != 0 ? m.r32(m.r32(m.g(0x211380)) + 4) + 0x12c : 0;
  const std::uint32_t player = m.r32(m.r32(m.g(0x211380)) + 0xc) != 0 ? m.r32(m.r32(m.g(0x211380)) + 0xc) : 0;
  const std::uint32_t facing = hit_side(m, player, target);
  if (m.r32(m.g(0x167ee8)) != facing) fallback.call(0x27eac, {m.g(0xfc7b6), facing});  // "<%d>\n"
  m.w32(m.g(0x167ee8), facing);
  for (std::uint32_t k = 0; k < 8; ++k) m.w32(lights(m) + 0x3c + 0x40 * k, 2);
  static const std::uint8_t kOff[8][3] = {{0, 2, 6}, {1, 2, 6}, {4, 0xff, 0xff}, {1, 3, 7}, {5, 0xff, 0xff}, {1, 3, 7}, {0, 3, 7}, {1, 3, 7}};
  if (facing < 8)
    for (const std::uint8_t k : kOff[facing])
      if (k != 0xff) m.w32(lights(m) + 0x3c + 0x40 * k, 0);
  return facing;
}

void scanner_status(Mem& m, Fallback& fallback, std::uint32_t buffer) {
  const std::uint32_t target = m.r32(m.r32(m.g(0x211380)) + 4), player = m.r32(m.r32(m.g(0x211380)) + 0xc);
  if (target == 0 || player == 0)
    for (std::uint32_t k = 0; k < 8; ++k) m.w32(lights(m) + 0x3c + 0x40 * k, 2);
  if (ri(m, m.g(0x167eec)) != 0) {
    const std::uint32_t systems = m.r32(m.r32(m.g(0x1896a8)) + 0x20);
    for (std::uint32_t k = 0; k < 8; ++k)
      if (m.r32(systems + 0x84c + 0x9c * k) != 0) m.w32(lights(m) + 0x3c + 0x40 * k, 1);
    for (std::uint32_t k = 0; k < 8; ++k) fallback.call(0x314cc, {lights(m) + 0x40 * k});
    for (const std::uint32_t item : {0x560u, 0x5b4u, 0x608u}) {
      const std::uint32_t view = m.r32(m.r32(m.g(0x1896a4)) + m.r32(m.g(0x210e18)) * 0x10 + 0x18);
      fallback.call(0x315c7, {m.r32(view + item)});
    }
  }
  if (player == 0) return;
  const std::uint32_t box = m.g(0x166434);
  fallback.call(0x33d84, {});
  fallback.call(0x33dde, {0});
  fallback.call(0x33d12, {0xad, 0});
  std::uint32_t lo, hi;
  if (m.r32(m.r32(m.g(0x211380)) + 4) != 0 && m.r32(m.r32(m.r32(m.g(0x211380)) + 4) + 0x24) == 0) {
    const std::uint32_t facing = shield_facing(m, fallback);
    text_box(m, fallback, box, m.r32(m.g(0x167f3c) + 4 * facing), 0xa9);
    const std::uint32_t systems = m.r32(m.r32(m.g(0x1896a8)) + 0x20);
    const std::uint32_t shield = systems + m.r32(m.g(0x167f1c) + 4 * facing) * 0x9c;
    split(double(ri(m, shield + 0x30)) / m.rd(m.g(0xfc76d)), lo, hi);
    fallback.call(0xb0b03, {buffer, m.g(0xfc764), lo, hi});  // "%4.2f"
    text_box(m, fallback, box + 0x14, buffer, 0xa9);
    fallback.call(0x33e04, {0x23e, 0x140, m.g(0xfc76a)});  // "MW"
  }
  number_box(m, fallback, box + 0x28, truncate_to_int(degrees(m, ri(m, player + 0x154))), 0xa9);
  number_box(m, fallback, box + 0x3c, truncate_to_int(degrees(m, ri(m, player + 0x150))), 0xa9);
  split(double(m.rf(player + 0x194)) / m.rd(m.g(0xfc77c)), lo, hi);
  fallback.call(0xb0b03, {buffer, m.g(0xfc775), lo, hi});  // "%.2f"
  text_box(m, fallback, box + 0x50, buffer, 0xa9);
  fallback.call(0x33e04, {0x233, 0x161, m.g(0xfc77a)});  // "c"
  fallback.call(0x33db1, {});
}

void select_target(Mem& m, Fallback& fallback, std::uint32_t ship) {
  const std::uint32_t panel = m.g(0x211374), self = m.g(0x211378);
  if (m.r32(panel) == 0) m.w32(panel, m.r32(m.r32(m.g(0x1896a4)) + 0x98));
  if (m.r32(self) == 0) m.w32(self, m.r32(m.r32(m.g(0x1896a4)) + 0x98) + 0x68);
  const std::uint32_t pictures = m.r32(m.r32(m.g(0x1896a4)) + 0xc);
  m.w32(m.r32(self) + 0x38, m.r32(m.r32(m.g(0x211380)) + 0xc));
  m.w32(m.r32(self) + 0x30, m.r32(pictures + 0x17c));
  m.w32(m.r32(self) + 0x34, m.r32(pictures + 0x180));
  if (ship == 0 || heavy_impact(m, ship)) return;
  if (m.r32(panel) == 0 || m.r32(ship + 0x564) == 0) return;
  m.w32(m.r32(panel) + 0x38, ship);
  m.w32(m.r32(m.g(0x211380)) + 4, ship);
  m.w32(m.r32(m.r32(m.g(0x211380)) + 0xc) + 0x548, ship);
  // Class: picture pair in the pictures record, and the voice line.
  std::uint32_t picture = 0;
  std::uint32_t voice = 0x46;
  const bool alt = m.r8(m.g(0x167f90)) != 0;
  switch (m.r8(ship + 0x18)) {
    case 0: picture = 0x15c; voice = alt ? 0x41 : 0x46; break;
    case 1: picture = 0x154; voice = 0x45; break;
    case 2: picture = 0x17c; break;
    case 3:
    case 9: picture = 0x16c; voice = 0x44; break;
    case 4: picture = 0x164; voice = alt ? 0x40 : 0x46; break;
    case 5: picture = 0x174; voice = 0x42; break;
    case 6: picture = 0x190; break;
    case 7: picture = 0x154; voice = 0x43; break;
    case 8: picture = 0x188; break;
    default: break;
  }
  if (picture != 0) {
    m.w32(m.r32(panel) + 0x30, m.r32(pictures + picture));
    m.w32(m.r32(panel) + 0x34, m.r32(pictures + picture + 4));
  } else {
    m.w32(m.r32(panel) + 0x30, 0);
    m.w32(m.r32(panel) + 0x34, 0);
  }
  fallback.call(0x75217, {7});
  fallback.call(0x75383, {voice, 0});
  if (ri(m, m.g(0x210e18)) == 5 && ri(m, m.g(0x167744)) == 7) fallback.call(0x3143f, {m.r32(panel)});
}

void log_message(Mem& m, Fallback& fallback, std::uint32_t log, std::uint32_t text) {
  if (m.r32(m.g(0x211370)) == 0) fallback.call(0x92b4e, {});
  if (m.r32(m.g(0x21137c)) & (1u << (log & 0x1f))) return;
  const std::uint32_t l = m.r32(m.g(0x211370)) + log * 0x30c;
  std::uint32_t dst = l + m.r32(l + 0x304) * 0x33, src = text, n = 0x32;
  for (; n != 0; --n) {
    const std::uint8_t c = m.r8(src);
    if (c == 0) break;
    ++src;
    m.w8(dst++, c);
  }
  for (; n != 0; --n) m.w8(dst++, 0);
  m.w32(l + 0x304, m.r32(l + 0x304) + 1);
  if (ri(m, l + 0x304) >= 0xf) m.w32(l + 0x304, m.r32(l + 0x304) - 0xf);
  if (m.r32(l + 0x304) == m.r32(l + 0x308)) {
    m.w32(l + 0x308, m.r32(l + 0x308) + 1);
    if (ri(m, l + 0x308) >= 0xf) m.w32(l + 0x308, m.r32(l + 0x308) - 0xf);
  }
}

void system_shares(Mem& m, std::uint32_t eng, const std::int32_t* list, std::uint32_t out) {
  float least = 1.0f, most = 0.0f;
  for (int i = 0; ; ) {
    const std::uint32_t s = eng + std::uint32_t(list[i]) * 0x9c;
    const double work = double(std::int32_t(m.r32(s + 0x30))) / double(std::int32_t(m.r32(s + 0x38)));
    if (work <= double(least) || work != work) least = float(work);
    const double hurt = double(std::int32_t(m.r32(s + 0x60))) / double(std::int32_t(m.r32(s + 0x70)));
    if (hurt >= double(most)) most = float(hurt);
    ++i;
    if (list[i] == -1) break;
  }
  if (0.0f >= least) least = 0.0f;
  if (0.0f >= most) most = 0.0f;
  m.wf(out, (1.0f <= least || least != least) ? 1.0f : least);
  m.wf(out + 4, (1.0f <= most || most != most) ? 1.0f : most);
}

void player_readings(Mem& m, std::uint32_t eng, std::uint32_t out) {
  // As the original builds the lists (one stack array reused: the 10th and 11th keep a stale 3 / 4).
  static const std::int32_t lists[11][5] = {{0x1d, 0x1e, 0x1f, -1}, {0x1b, 0x1c, -1}, {0xd, 0xf, 0x11, -1}, {0xe, 0x10, 0x12, -1},
                                            {0x20, 0x21, 0x22, -1}, {0x13, -1}, {0x14, -1}, {0, 1, 5, -1}, {6, 7, 3, -1},
                                            {6, 0, 3, 4, -1}, {7, 1, 2, 4, -1}};
  static const std::uint32_t at[11] = {0x28, 0x48, 0x50, 0x38, 0x20, 0x40, 0x30, 0x18, 0x10, 0x8, 0};
  for (int k = 0; k < 11; ++k) system_shares(m, eng, lists[k], out + at[k]);
}

void enemy_readings(Mem& m, std::uint32_t eng, std::uint32_t out) {
  static const std::int32_t lists[11][4] = {{0x10, 0x12, -1}, {0xf, 0x13, -1}, {8, -1}, {9, -1}, {0x11, 0x12, 0x13, -1}, {0xa, -1},
                                            {0xb, -1}, {0, -1}, {5, -1}, {4, 3, -1}, {1, 2, -1}};
  static const std::uint32_t at[11] = {0x28, 0x48, 0x50, 0x38, 0x20, 0x40, 0x30, 0x18, 0x10, 0x8, 0};
  for (int k = 0; k < 11; ++k) system_shares(m, eng, lists[k], out + at[k]);
}

std::int32_t facing_system(Mem& m, std::uint32_t ship, std::uint32_t other) {
  const std::int32_t side = std::int32_t(hit_side(m, ship, other + 0x12c));  // 0x8aac1
  switch (side) {
    case 0: case 1: case 2: return side;
    case 3: return 2;
    case 4: case 5: return 3;
    case 6: return 4;
    case 7: return 5;
    default: return 0;
  }
}

void relative_angles(Mem& m, std::uint32_t ship, std::uint32_t other, std::uint32_t bearing, std::uint32_t elevation) {
  float p[3], q[3];
  m.rfv(ship + 0x12c, p, 3);
  m.rfv(other + 0x12c, q, 3);
  float v[3] = {q[0] - p[0], p[2] - q[2], q[1] - p[1]};
  float mat[9], r[3];
  inverse_rotation_matrix(std::int32_t(m.r32(ship + 0x150)), std::int32_t(m.r32(ship + 0x154)), std::int32_t(m.r32(ship + 0x158)), mat);
  transform(r, v, mat);
  auto wrap = [&](std::uint32_t a, std::int32_t angle) {
    if (angle > 0x2000) angle -= 0x4000;
    if (angle < 0) angle += 0x4000;
    m.w32(a, std::uint32_t(angle));
  };
  wrap(bearing, angle_of(r[0], r[2]));
  const float flat[3] = {r[0], 0.0f, r[2]};
  wrap(elevation, angle_of(-r[1], length(flat)));
}

void message_log_display(Mem& m, Fallback& fallback, std::uint32_t log) {
  if (m.r32(m.g(0x211370)) == 0) return;
  const std::uint32_t b = m.r32(m.g(0x211370)) + log * 0x30c;
  auto clock = [&] { return std::int32_t(m.r32(m.g(0x159554))); };
  auto si = [&](std::uint32_t a) { return std::int32_t(m.r32(a)); };
  std::int32_t prev = si(b + 0x308) - 1, prev2 = si(b + 0x308) - 2;
  if (prev < 0) prev += 0xf;
  if (prev2 < 0) prev2 += 0xf;
  mark_dirty_rows(m, 0x82, 0x1b8, 0x17f, 0x1da);  // 0x345ba
  clear_rows(m, 0x82, 0x1b8, 0x17f, 0x1da, 0);    // 0x14a94
  const std::uint32_t cur = b + m.r32(b + 0x308) * 0x33;
  if (m.r8(cur) != 0) fallback.call(0x33e04, {0x82, 0x1d0, cur});
  if (m.r8(b + std::uint32_t(prev) * 0x33) != 0) fallback.call(0x33e04, {0x82, 0x1c4, b + std::uint32_t(prev) * 0x33});
  if (m.r8(b + std::uint32_t(prev2) * 0x33) != 0) fallback.call(0x33e04, {0x82, 0x1b8, b + std::uint32_t(prev2) * 0x33});
  std::int32_t gap;
  if (si(b + 0x300) - clock() > 0) gap = si(b + 0x300) - clock();
  else gap = -(si(b + 0x300) - clock());
  if (gap > 0x8868) m.w32(b + 0x300, std::uint32_t(clock()));
  if (!(clock() > si(b + 0x300))) return;
  m.w32(b + 0x308, m.r32(b + 0x308) + 1);
  if ((si(b + 0x308) == 0xf && si(b + 0x304) == 0) || si(b + 0x308) == si(b + 0x304)) {
    m.w32(b + 0x308, m.r32(b + 0x308) - 1);
    if (si(b + 0x308) < 0) m.w32(b + 0x308, m.r32(b + 0x308) + 0xf);
  }
  m.w32(b + 0x300, std::uint32_t(clock() + 0x48));
  if (si(b + 0x308) >= 0xf) m.w32(b + 0x308, m.r32(b + 0x308) - 0xf);
}

void target_display(Mem& m, Fallback& fallback, std::uint32_t mode, std::uint32_t esp) {
  const std::uint32_t ebp = esp - 0x10;
  const std::uint32_t buf = ebp - 0xe4, readings = ebp - 0xac;
  const std::uint32_t boxes = m.g(0x166434), shown = m.g(0x211348), palette = m.g(0x21134c);
  const std::uint32_t ships = m.r32(m.g(0x211380));
  // memset b1560 and memcpy b2829 inline (ClearRows inside the text boxes uses memset too).
  auto zero = [&](std::uint32_t a, std::uint32_t n) {
    for (std::uint32_t k = 0; k < n; ++k) m.w8(a + k, 0);
  };
  auto upload = [&] {
    for (std::uint32_t k = 0; k < 0x21; ++k) m.w8(m.g(0x20f9c7) + k, m.r8(palette + k));
    fallback.call(0x148f8, {});
  };
  auto blank = [&] {
    zero(palette, 0x21);
    upload();
  };
  if (mode == 0x10) {
    m.w32(shown, 0);
    return;
  }
  fallback.call(0x33d84, {});
  fallback.call(0x33dde, {0});
  fallback.call(0x33d12, {0xad, 0});
  std::uint32_t ship, other;
  auto name = [&](std::uint32_t s) { return m.r32(m.g(0x167ef0) + 4 * std::uint32_t(std::int32_t(m.r32(s + 0x15)) >> 24)); };
  if (mode == 0) {
    ship = m.r32(ships + 0xc);
    other = m.r32(ships + 4);
    if (ship == 0 || m.r32(m.g(0x211378)) == 0 || m.r32(ship + 0x564) == 0) {
      blank();
      return;
    }
    player_readings(m, m.r32(m.r32(ship + 0x564) + 0x20), readings);  // 0x91889
    text_box(m, fallback, boxes + 0xa0, name(ship), 0);  // 0x92f63
  } else {
    ship = m.r32(ships + 4);
    other = m.r32(ships + 0xc);
    if (ship == 0 || m.r32(m.g(0x211374)) == 0 || m.r32(ship + 0x564) == 0 || heavy_impact(m, ship) ||
        m.r32(ship + 0x24) != 0 || (m.r8(m.r32(ships + 0xc) + 0x2a) & 0x80)) {
      blank();
      return;
    }
    const std::uint32_t eng = m.r32(m.r32(ship + 0x564) + 0x20);
    enemy_readings(m, eng, readings);                    // 0x91aa7
    const std::int32_t facing = facing_system(m, other, ship);  // 0x93538
    clear_rows(m, 0x102, 0x1a6, 0x17c, 0x1ae, 0);  // 0x14a94
    const std::int32_t kind = std::int32_t(m.r32(ship + 0x15)) >> 24;
    if ((kind == 0 || kind == 4) && m.r8(m.g(0x167f90)) == 0)
      text_box(m, fallback, boxes + 0xa0, m.g(0xfc70c), 0);  // "Alien vessel"
    else
      text_box(m, fallback, boxes + 0xa0, name(ship), 0);
    if (facing >= 0 && facing <= 5) {
      const std::uint32_t sys = eng + std::uint32_t(facing) * 0x9c;
      fallback.call(0xb0b03, {buf, m.g(0xfc719), sys});  // "%s"
      fallback.call(0x33e04, {0xea, 0x1a6, buf});
      std::uint32_t lo, hi;
      split(double(std::int32_t(m.r32(sys + 0x30))) / m.rd(m.g(0xfc72a)), lo, hi);
      fallback.call(0xb0b03, {buf, m.g(0xfc71c), lo, hi});  // "Pwr: %3.2f MW"
      fallback.call(0x33e04, {0x140, 0x1a6, buf});
      mark_dirty_rows(m, 0x102, 0x1a6, 0x17c, 0x1ae);  // 0x345ba
    }
    if (m.r8(m.r32(ships + 0xc) + 0x2b) & 1) zero(ebp - 0x64, 0x38);
  }
  if (other != 0) {
    float p[3], q[3];
    m.rfv(ship + 0x12c, p, 3);
    m.rfv(other + 0x12c, q, 3);
    const float dist = distance(p, q);
    fallback.call(0xb0b03, {buf, m.g(0xfc732), std::uint32_t(truncate_to_int(double(dist) * double(m.rf(m.g(0xfc743)))))});
    text_box(m, fallback, boxes + 0x64, buf, 0xa9);
    fallback.call(0x33e04, {0x1bd, 0x153, m.g(0xfc735)});  // "Km"
    relative_angles(m, other, ship, ebp - 0xf8, ebp - 0xf4);  // 0x933cd
    fallback.call(0xb0b03, {buf, m.g(0xfc738), std::uint32_t(truncate_to_int(degrees(m, std::int32_t(m.r32(ship + 0x150)))))});
    text_box(m, fallback, boxes + 0x78, buf, 0xa9);
    fallback.call(0x33e04, {0x1a5, 0x18b, m.g(0xfc73c)});  // "MK"
    fallback.call(0xb0b03, {buf, m.g(0xfc73f), std::uint32_t(truncate_to_int(degrees(m, std::int32_t(m.r32(ship + 0x154)))))});
    fallback.call(0x33e04, {0x1b8, 0x18b, buf});
    float a[3], b[3], d[3];
    m.rfv(other + 0x138, a, 3);
    m.rfv(ship + 0x138, b, 3);
    for (int k = 0; k < 3; ++k) d[k] = a[k] - b[k];
    float closing = length(d);
    if (plane_side(a, b) == 1) closing = -closing;
    std::uint32_t lo, hi;
    split(double(closing) / m.rd(m.g(0xfc758)), lo, hi);
    fallback.call(0xb0b03, {buf, m.g(0xfc747), lo, hi});  // "%1.2f"
    text_box(m, fallback, boxes + 0x8c, buf, 0xa9);
    split(double(m.rf(ship + 0x194)) / m.rd(m.g(0xfc758)), lo, hi);
    fallback.call(0xb0b03, {buf, m.g(0xfc74d), lo, hi});  // "%.2f"
    fallback.call(0x33e04, {0x1a0, 0x1c3, m.g(0xfc752)});
    fallback.call(0x33e04, {0x1af, 0x1c3, m.g(0xfc754)});
    fallback.call(0x33e04, {0x1b8, 0x1c3, buf});
    fallback.call(0x33e04, {0x1cb, 0x1c3, m.g(0xfc756)});
    message_log_display(m, fallback, m.r32(ship + 0x1c));  // 0x92cc3
  }
  fallback.call(0x33db1, {});
  bool changed = false;
  if (m.r32(shown) != ship) {
    m.w32(shown, ship);
    changed = true;
    zero(palette, 0x21);
  }
  const float scale = m.rf(m.g(0xfc760));
  for (std::uint32_t i = 0; i < 0xb; ++i) {
    std::uint8_t lo = std::uint8_t(truncate_to_int(double(m.rf(readings + 8 * i)) * double(scale)));
    std::uint8_t hi = std::uint8_t(truncate_to_int(double(m.rf(readings + 8 * i + 4)) * double(scale)));
    if (hi != 0) hi = std::uint8_t(hi + 0x1f);
    if (lo != 0) lo = std::uint8_t(lo + 0x1f);
    if (hi != m.r8(palette + 3 * i)) {
      m.w8(palette + 3 * i, hi);
      changed = true;
    }
    if (lo != m.r8(palette + 3 * i + 1)) {
      m.w8(palette + 3 * i + 1, lo);
      changed = true;
    }
    m.w8(palette + 3 * i + 2, 0);
  }
  if (changed) upload();
}

}  // namespace afu::space
