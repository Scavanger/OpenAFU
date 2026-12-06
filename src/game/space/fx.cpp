// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/fx.h"

#include "afu/space/stars.h"

namespace afu::space {

namespace {
void swap_textures(Mem& m, std::uint32_t object, std::uint32_t list) {
  const std::uint32_t swaps = m.r32(object + 0x11c);
  if (swaps == 0) return;
  for (std::int32_t k = 0; k < std::int32_t(m.r32(swaps)); ++k) {
    const std::uint32_t texture = m.r32(m.r32(swaps + list) + 4 * std::uint32_t(k));
    const std::uint32_t slot = m.r32(m.r32(swaps + 0xc) + 4 * std::uint32_t(k));
    if (texture != 0 && slot != 0) m.w32(slot, texture);
  }
}
std::uint32_t first_material(Mem& m, std::uint32_t object) {
  return m.r32(m.r32(m.r32(m.r32(object + 0xc4) + 0x18) + 8) + 0xc);
}
}  // namespace

void object_effects_on(Mem& m, Fallback& fallback, std::uint32_t object) {
  swap_textures(m, object, 4);
  if (m.r32(object + 0x110) == 0) return;
  std::uint32_t material = first_material(m, object);
  if (material == 0) {  // "No material." (space\fx.cpp line 424)
    fallback.call(0x27eac, {m.g(0xf97f1), m.g(0xf97e4)});
    fallback.call(0x27eac, {m.g(0xf9805), m.g(0xf97f5), 0x1a8});
    const std::uint32_t r = fallback.call(0x12e60, {});
    fallback.call(0x1422c, {0, m.g(0xf9829), r});
  }
  for (std::int32_t k = 0; k < std::int32_t(m.r32(object + 0x118)); ++k) {
    if (material != 0) m.w32(material + 4, m.r32(object + 0x110));
    material += 0x24;
  }
}

void object_effects_off(Mem& m, std::uint32_t object) {
  swap_textures(m, object, 8);
  std::uint32_t material = first_material(m, object);
  for (std::int32_t k = 0; k < std::int32_t(m.r32(object + 0x118)); ++k) {
    if (material != 0) m.w32(material + 4, 0);
    material += 0x24;
  }
}

void effect_ends(Mem& m, Fallback& fallback, std::uint32_t object) {
  if (m.r32(object + 0x110) == 0) return;
  if (m.r8(object + 0x29) & 0x20) {
    m.w32(object + 0x114, 0xfffffbbcu);
    fallback.call(0x75090, {0x3f, 0});
  }
  m.w32(object + 0x7c0, 0);
}

void effect_timer(Mem& m, Fallback& fallback, std::uint32_t ship) {
  if (std::int32_t(m.r32(ship + 0x7c0)) > std::int32_t(m.r32(m.g(0x159554)))) return;
  effect_ends(m, fallback, ship);
  const std::uint32_t record = m.r32(ship + 0x564);
  auto system = [&](std::uint32_t k) { return m.r32(record + 0x20) + k * 0x9c; };
  for (std::uint32_t k = 0; k < m.r32(record + 0x24); ++k) {
    if (m.r32(system(k) + 0x20) != 7) continue;
    do {
      m.w32(system(k) + 0x30, random_below(m, 0x14));
      ++k;
    } while (m.r32(system(k) + 0x20) == 7);
    return;
  }
}

}  // namespace afu::space
