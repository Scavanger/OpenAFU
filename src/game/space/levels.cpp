// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/levels.h"

#include <cmath>
#include "afu/space/sound.h"

#include "afu/space/gfx.h"
#include "afu/space/math3d.h"
#include "afu/space/ai.h"
#include "afu/space/scanner.h"
#include "afu/space/small.h"
#include "afu/space/sound.h"
#include "afu/space/ui.h"
#include "afu/space/weapons.h"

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

void delegate_slider(Mem& m, std::uint32_t s) {
  const std::uint32_t pics = m.r32(m.r32(m.g(0x1896a4)) + 0xc);
  const bool on = m.r8(m.r32(m.g(0x1896a4)) + 0x75) != 0;
  m.w32(s + 0x60, m.r32(pics + (on ? 0x38 : 0x3c)));
  m.w32(s + 0x64, m.r32(m.r32(m.r32(m.g(0x1896a4)) + 0xc) + (on ? 0x3c : 0x38)));
  if (m.r32(m.g(0x167744)) == 7) slider_release(m, s);  // 0x2935b
}

void toggle_weapons_lock(Mem& m, Fallback& fallback, std::uint32_t esp) {
  m.w8(m.g(0x210d60), m.r8(m.g(0x210d60)) == 0 ? 1 : 0);
  weapons_lock(m, fallback, m.r8(m.g(0x210d60)) != 0, esp - 0x10 - 4 - 4 - 4);  // 0x794f3
  m.w8(m.g(0x210e04), 1);
}

void toggle_delegate(Mem& m, Fallback& fallback, std::uint32_t slider, std::uint32_t esp) {
  if (m.r32(m.g(0x1896a4)) == 0) return;
  const std::uint32_t flag = m.r32(m.g(0x1896a4)) + 0x75;
  m.w8(flag, m.r8(flag) == 0 ? 1 : 0);
  auto player = [&] { return m.r32(m.r32(m.g(0x211380)) + 0xc); };
  if (m.r8(m.r32(m.g(0x1896a4)) + 0x75) != 0) {
    sound_by_id(m, fallback, 5, 0);  // 0x75090
    sound_after(m, fallback, 7, 0);  // 0x75383
    const std::uint32_t list = m.r32(m.g(0x211380));
    if (list != 0 && m.r32(list) > 1) {
      bool enemy = false;
      for (std::uint32_t i = 1; i < m.r32(m.r32(m.g(0x211380))); ++i)
        if ((m.r8(m.r32(m.r32(m.g(0x211380)) + 0x10 + 4 * i) + 0x2b) & 8) == 0) enemy = true;
      if (enemy) {
        battle_stations(m, fallback);  // 0x7a560
        m.w8(m.g(0x210d60), 0);
        toggle_weapons_lock(m, fallback, esp - 0x10 - 0x14 - 4);  // 0x794a0
        weapon_buttons_full(m);                                   // 0x79164
        m.w32(m.r32(m.r32(m.r32(m.g(0x1896a4)) + 0x28) + 0xe3c) + 4, 100);
        m.w32(m.r32(m.r32(m.r32(m.g(0x1896a4)) + 0x28) + 0xe90) + 4, 100);
        if (m.r8(m.g(0x210d95)) != 0) delegate_script(m, fallback, m.r32(player() + 0x550));  // 0x7d55e
        if (m.r32(m.g(0x210d5c)) != 4) fallback.call(0x7a2cc, {4});
      }
    }
    m.w8(player() + 0x554, 1);
  } else {
    m.w8(player() + 0x554, 0);
    m.w8(player() + 0x1c4, 0);
    for (std::uint32_t o : {0x1b8u, 0x1bcu, 0x1c0u, 0x160u, 0x164u, 0x168u}) m.w32(player() + o, 0);
  }
  if (slider != 0) delegate_slider(m, slider);  // 0x6b8c6
}

void weapon_buttons_off(Mem& m) {
  for (std::uint32_t i = 0; i < 5; ++i) {
    const std::uint32_t b = m.r32(m.r32(m.g(0x1896a0)) + i * 16 + 0x38);
    m.w8(b, 0);
    m.w8(b + 0xa8, 1);
    m.w32(b + 0xe8, m.g(0x79e7c));
  }
  m.w8(m.g(0x210e04), 1);
}

void weapon_buttons_on(Mem& m) {
  for (std::uint32_t i = 0; i < 5; ++i) {
    const std::uint32_t b = m.r32(m.r32(m.g(0x1896a0)) + i * 16 + 0x38);
    m.w8(b, 1);
    m.w8(b + 0xa8, 0);
    m.w32(b + 0xe8, 0);
  }
  m.w8(m.g(0x210e04), 1);
}

void reset_panel_buttons(Mem& m) {
  for (std::uint32_t i = 0; i < 6; ++i) {
    const std::uint32_t b = m.r32(m.r32(m.g(0x1896a4)) + i * 16 + 0x18);
    m.w8(b, 0);
    m.w8(b + 0x930, 1);
  }
  m.w8(m.g(0x210e04), 1);
}

void new_message_logs(Mem& m, Fallback& fallback) {
  m.w32(m.g(0x211370), fallback.call(0x276ec, {0x2184, m.g(0xfc799), m.g(0xfc784), 0x3d6}));  // AllocZeroed
  for (std::uint32_t k = 0; k < 4; ++k) m.w8(m.r32(m.g(0x211370)) + k, 0);  // memset(p, 0, 4)
}

std::int32_t system_percent(Mem& m, std::uint32_t s) {
  const double q = double(std::int32_t(m.r32(s + 0x30))) / double(std::int32_t(m.r32(s + 0x38)));
  return std::int32_t(std::trunc(q * m.rd(m.g(0xf8163))));  // 0xb6dca, fistp
}

std::int32_t shields_percent(Mem& m, std::uint32_t eng) {
  if (eng == 0) eng = m.r32(m.g(0x1896a8));
  const std::int32_t a = system_percent(m, m.r32(eng + 0x20) + 0xea0), b = system_percent(m, m.r32(eng + 0x20) + 0xf3c),
                     c = system_percent(m, m.r32(eng + 0x20) + 0xfd8);
  const std::int32_t ab = a > b ? a : b;
  return ab > c ? ab : c;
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

void set_system_levels(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t kind, std::uint32_t mode) {
  if (ship == 0) ship = m.r32(m.g(0x1896a8));
  const std::uint32_t sys = m.r32(ship + 0x20);
  if (!((std::int32_t(kind) > 0 && std::int32_t(kind) < 0xe) || kind == 0x100e)) {
    fallback.call(0x27eac, {m.g(0xf807a), m.g(0xf8065), m.g(0xf804e), 0x45a});  // "ERROR: %s FILE: %s LINE: %d"
    return;
  }
  for (std::uint32_t i = 0; i < 0x23; ++i) {
    const std::uint32_t e = sys + i * 0x9c;
    if (m.r32(e + 0x20) != kind && kind != 0x100e) continue;
    if (mode & 0xf00) {
      m.w32(e + 0x60, mode & 0xff);
      m.w32(e + 0x30, 0);
      continue;
    }
    m.w32(e + 0x30, 0);
    const double normal = double(std::int32_t(m.r32(e + 0x70)));
    switch (mode) {
      case 1: m.w32(e + 0x60, 0); break;
      case 2: m.w32(e + 0x60, m.r32(e + 0x70)); break;
      case 3: m.w32(e + 0x60, m.r32(e + 0x60) + std::uint32_t(truncate_to_int(normal * double(m.rf(m.g(0xf8046)))))); break;
      case 4: m.w32(e + 0x60, m.r32(e + 0x60) - std::uint32_t(truncate_to_int(normal * double(m.rf(m.g(0xf804a)))))); break;
      default: break;
    }
  }
}

}  // namespace afu::space
