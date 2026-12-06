// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/fx.h"

#include "afu/space/math3d.h"
#include "afu/space/render3d.h"
#include "afu/space/scanner.h"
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

void place_object(Mem& m, std::uint32_t object, std::uint32_t position) {
  m.w32(object, m.r32(position));
  m.wf(object + 4, -m.rf(position + 8));
  m.w32(object + 8, m.r32(position + 4));
}

void turn_object(Mem& m, std::uint32_t object, std::uint32_t a, std::uint32_t b, std::uint32_t c) {
  m.w32(object + 0xc, a & 0x3fff);
  m.w32(object + 0x10, b & 0x3fff);
  m.w32(object + 0x14, c & 0x3fff);
}

void angles_between(const float* p1, const float* p2, std::int32_t out[2]) {
  out[0] = angle_of(p1[0] - p2[0], p1[1] - p2[1]);
  const float dz = p1[2] - p2[2];
  const float a[3] = {p1[0], p1[1], 0.0f}, b[3] = {p2[0], p2[1], 0.0f};
  out[1] = angle_of(dz, distance(a, b));
  out[0] &= 0x3fff;
  out[1] &= 0x3fff;
}

std::int32_t animate_texture(Mem& m, Fallback& fallback, std::uint32_t r) {
  if (r == 0) {
    fallback.call(0x27eac, {m.g(0xfc149), m.g(0xfc12e), m.g(0xfc119), 0x1c2});  // "ERROR: %s FILE: %s LINE: %d"
    return 0;
  }
  const std::uint32_t anim = m.r32(r);
  if (m.r8(r + 0x1c) != 0) {
    fallback.call(0x333ad, {m.r32(anim + 0x14), m.r32(anim + 0x18), m.r32(anim + 4 * m.r32(r + 0x14) + 0x1c), m.r32(r + 0x18)});
    m.w32(m.r32(r + 8) + 0x14, m.r32(r + 0x18));
  } else {
    m.w32(m.r32(r + 8) + 0x14, m.r32(m.r32(r) + 4 * m.r32(r + 0x14) + 0x1c));
  }
  auto clock = [&] { return std::int32_t(m.r32(m.g(0x159554))); };
  if (std::int32_t(m.r32(r + 0x10) + m.r32(m.r32(r) + 4)) < clock()) {
    m.w32(r + 0x14, m.r32(r + 0x14) + 1);
    m.w32(r + 0x10, std::uint32_t(clock()));
  }
  if (std::int32_t(m.r32(r + 0x14)) < 0 || std::int32_t(m.r32(r + 0x14)) >= std::int32_t(m.r32(m.r32(r) + 0xc))) m.w32(r + 0x14, 0);
  if (m.r32(r + 4) != 0) m.w32(m.r32(r + 4), m.r32(r + 8));
  return std::int32_t(m.r32(r + 0x14));
}

void shield_effect(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t stale_roll) {
  const std::uint32_t flash = m.r32(ship + 0x70c);
  float hit[3], pos[3];
  m.rfv(m.r32(flash + 0x1c), hit, 3);
  m.rfv(ship + 0x12c, pos, 3);
  std::int32_t a[2];
  angles_between(hit, pos, a);
  const std::uint32_t roll = stale_roll & 0x3fff;
  place_object(m, m.r32(m.r32(ship + 0x70c) + 0xb0), ship + 0x12c);
  turn_object(m, m.r32(m.r32(ship + 0x70c) + 0xb0), std::uint32_t(a[0]) & 0x3fff, std::uint32_t(a[1]) & 0x3fff, roll);
  float v[3];
  vector_along(v, m.rf(ship + 0x2c), a[0] & 0x3fff, a[1] & 0x3fff);
  const std::uint32_t f = m.r32(ship + 0x70c);
  m.wf(f + 4, v[0] + m.rf(ship + 0x12c));
  m.wf(f + 8, v[1] + m.rf(ship + 0x130));
  m.wf(f + 0xc, v[2] + m.rf(ship + 0x134));
  place_object(m, m.r32(m.r32(ship + 0x70c) + 0xb0), m.r32(ship + 0x70c) + 4);
  if (animate_texture(m, fallback, m.r32(m.r32(ship + 0x70c) + 0x30)) == 0) {
    fallback.call(0x8941b, {m.r32(m.r32(ship + 0x70c) + 0x30)});
    m.w32(m.r32(ship + 0x70c) + 0x30, 0);
    m.w8(ship + 0x710, 0);
  } else if (std::int32_t(m.r32(m.g(0x167744))) == 7) {
    NativePipeline pipeline(m, fallback);
    render_object(m, pipeline, m.r32(m.r32(ship + 0x70c) + 0xb0));
  }
}

void drift_effect(Mem& m, std::uint32_t e) {
  m.wf(e + 4, m.rf(e + 0x10) + m.rf(e + 4));
  m.wf(e + 8, m.rf(e + 0x14) + m.rf(e + 8));
  m.wf(e + 0xc, m.rf(e + 0x18) + m.rf(e + 0xc));
  place_object(m, m.r32(e + 0xb0), e + 4);
}

void explosion_effect(Mem& m, Fallback& fallback, std::uint32_t object) {
  auto anim = [&] { return m.r32(m.r32(object + 0x704) + 0x30); };
  if (anim() == 0) {
    fallback.call(0x27eac, {m.g(0xf9602), m.g(0xf95e6), m.g(0xf95d6), 0xdb});  // "ERROR: %s FILE: %s LINE: %d"
    m.w8(object + 0x708, 0);
    return;
  }
  if (animate_texture(m, fallback, anim()) == 0) {
    fallback.call(0x8941b, {anim()});
    m.w32(m.r32(object + 0x704) + 0x30, 0);
    m.w8(object + 0x708, 0);
    return;
  }
  if (m.r32(m.r32(anim()) + 0xc) - 1 == m.r32(anim() + 0x14) && m.r32(object + 0x11c) != 0)
    swap_texture(m, fallback, object, std::int32_t(random_below(m, m.r32(m.r32(object + 0x11c)) - 1)));
  drift_effect(m, m.r32(object + 0x704));
  if (std::int32_t(m.r32(m.g(0x167744))) == 7) {
    NativePipeline pipeline(m, fallback);
    render_object(m, pipeline, m.r32(m.r32(object + 0x704) + 0xb0));
  }
}

void fade_effect(Mem& m, Fallback& fallback, std::uint32_t object) {
  m.w32(object + 0x110, m.r32(object + 0x110) + m.r32(object + 0x114));
  if (std::int32_t(m.r32(object + 0x110)) >= 0x4000) {
    m.w32(object + 0x114, 0);
    m.w32(object + 0x110, 0x4000);
    m.w32(object + 0x7c0, m.r32(m.g(0x159554)) + 0x16bc);
  }
  if (std::int32_t(m.r32(object + 0x110)) <= 0) {
    m.w32(object + 0x114, 0);
    m.w32(object + 0x110, 0);
    m.w32(object + 0x7c0, 0);
    select_target(m, fallback, object);
    fallback.call(0x78440, {m.r32(m.r32(m.g(0x211380)) + 0xc)});
  }
  std::uint32_t material = first_material(m, object);
  for (std::int32_t k = 0; k < std::int32_t(m.r32(object + 0x118)); ++k) {
    if (material != 0) m.w32(material + 4, m.r32(object + 0x110));
    material += 0x24;
  }
}

void swap_texture(Mem& m, Fallback& fallback, std::uint32_t object, std::int32_t k) {
  if ((m.r8(object + 0x29) & 8) == 0) return;
  const std::uint32_t swaps = m.r32(object + 0x11c);
  if (swaps == 0) {
    fallback.call(0x27eac, {m.g(0xf98c1), m.g(0xf98a3), m.g(0xf9893), 0x1df});
    return;
  }
  if (!(k < std::int32_t(m.r32(swaps)))) {
    fallback.call(0x27eac, {m.g(0xf990c), m.g(0xf98ee), m.g(0xf98de), 0x1e5});
    return;
  }
  const std::uint32_t material = first_material(m, object);
  if (material == 0) {  // "No material."
    fallback.call(0x27eac, {m.g(0xf9936), m.g(0xf9929)});
    fallback.call(0x27eac, {m.g(0xf994a), m.g(0xf993a), 0x1eb});
    const std::uint32_t r = fallback.call(0x12e60, {});
    fallback.call(0x1422c, {0, m.g(0xf996e), r});
  }
  const std::uint32_t uk = std::uint32_t(k);
  if (m.r32(m.r32(swaps + 4) + 4 * uk) == 0 || m.r32(m.r32(swaps + 8) + 4 * uk) != 0) return;
  m.w32(m.r32(swaps + 8) + 4 * uk, m.r32(material + uk * 0x24 + 0xc));
  m.w32(material + uk * 0x24 + 0xc, m.r32(m.r32(swaps + 4) + 4 * uk));
  m.w32(m.r32(swaps + 0xc) + 4 * uk, material + uk * 0x24 + 0xc);
  fallback.call(0x279a4, {});
  fallback.call(0x27eac, {m.g(0xf997b), material + uk * 0x24 + 0x10});  // "Swapped %s\n"
}

}  // namespace afu::space
