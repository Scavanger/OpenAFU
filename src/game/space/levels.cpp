// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/levels.h"
#include "afu/space/sound.h"

#include "afu/space/gfx.h"
#include "afu/space/scanner.h"

namespace afu::space {

void set_power_level(Mem& m, Fallback& fallback, std::uint32_t esp, std::int32_t level) {
  if (level < 0 || level > 4) return;
  const std::uint32_t slot = m.g(0x210d64) + std::uint32_t(level) * 4;
  std::uint32_t table = m.r32(slot);
  if (table == 0) {
    const std::uint32_t ebp = esp - 0x10, digits = ebp - 4, name = ebp - 0x1c;
    // itoa(level, digits, 10); strcpy(name, "level"); strcat(name, digits); strcat(name, ".dat")
    m.w8(digits, std::uint8_t('0' + level));
    m.w8(digits + 1, 0);
    std::uint32_t p = name;
    for (std::uint32_t q = m.g(0xf953f); m.r8(q) != 0; ++q) m.w8(p++, m.r8(q));
    for (std::uint32_t q = digits; m.r8(q) != 0; ++q) m.w8(p++, m.r8(q));
    for (std::uint32_t q = m.g(0xf9545); m.r8(q) != 0; ++q) m.w8(p++, m.r8(q));
    m.w8(p, 0);
    const std::uint32_t where = fallback.call(0x16894, {});
    m.w32(slot, fallback.call(0x2160c, {name, where}));  // ResourceOpen
    if (m.r32(slot) == 0) return;
    table = m.r32(slot);
  }
  for (std::int32_t i = 0; i < std::int32_t(m.r32(m.r32(m.g(0x1896a8)) + 0x24)); ++i) {
    const std::uint32_t s = m.r32(m.r32(m.g(0x1896a8)) + 0x20) + std::uint32_t(i) * 0x9c;
    m.w32(s + 0x98, m.r32(table + std::uint32_t(i) * 4));
    m.w32(s + 0x90, m.r32(table + std::uint32_t(i) * 4));
  }
  if (level == 4 && m.r8(m.g(0x210d61)) == 0) battle_stations(m, fallback);  // 0x7a560
  if (m.r32(m.r32(m.g(0x1896a4))) == 0) {
    for (std::uint32_t k = 0; k < 5; ++k) m.w8(m.r32(m.r32(m.r32(m.g(0x1896a4)) + 0x48) + (k + 0x23) * 0x54 + 0x20), 0);
    const std::uint32_t box = m.r32(m.r32(m.r32(m.g(0x1896a4)) + 0x48) + (std::uint32_t(level) + 0x23) * 0x54 + 0x20);
    m.w8(box, 1);
    if (m.r32(m.g(0x210e18)) == 3 && m.r32(m.g(0x167744)) == 7) draw_cleared_box(m, box);  // 0x32073
  }
  m.w32(m.g(0x210d5c), std::uint32_t(level));
}

void battle_stations(Mem& m, Fallback& fallback) {
  const std::uint32_t eng = m.r32(m.g(0x1896a8));
  if (m.r32(m.g(0x1896a4)) != 0 && m.r32(m.r32(m.g(0x1896a4))) == 0) {
    const std::uint32_t light = m.r32(m.r32(m.r32(m.g(0x1896a4)) + 0x48) + 0xa4c);
    m.w8(light + 1, 1);
    if (m.r32(m.g(0x210e18)) == 3 && m.r32(m.g(0x167744)) == 7) draw_button_picture(m, light);  // 0x315c7
    if (m.r32(m.g(0x167744)) == 7) log_message(m, fallback, 2, m.g(0xf954a));  // "Shields raised to 100%"
  }
  for (std::int32_t i = 0; i < std::int32_t(m.r32(eng + 0x24)); ++i) {
    const std::uint32_t s = m.r32(eng + 0x20) + std::uint32_t(i) * 0x9c;
    if (m.r32(s + 0x20) != 7 || m.r32(s + 0x60) != 0) continue;
    if (m.r8(m.g(0x210d58)) == 0) m.w32(s + 0x30, m.r32(s + 0x38));
    m.w32(s + 0x34, m.r32(s + 0x38));
    m.w32(s + 0x98, m.r32(s + 0x38));
    m.w32(s + 0x90, 0);
    if (m.r32(s + 0x88) != 0) m.w32(m.r32(s + 0x88), 100);
  }
  if (m.r8(m.g(0x210d61)) == 0 && (m.r32(m.g(0x167744)) == 7 || m.r32(m.g(0x167744)) == 9)) {
    sound_later(m, fallback, std::int32_t(0x18), std::int32_t(0x1b4), std::uint8_t(0));
    sound_later(m, fallback, std::int32_t(0x60), std::int32_t(0x2d7), std::uint8_t(0));
  }
  m.w8(m.g(0x210d61), 1);
  m.w8(m.g(0x210d58), 1);
}

}  // namespace afu::space
