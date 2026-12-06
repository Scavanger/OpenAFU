// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/scanner.h"

#include <cstring>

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

}  // namespace afu::space
