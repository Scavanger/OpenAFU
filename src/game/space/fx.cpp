// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/fx.h"
#include "afu/space/setup.h"
#include "afu/space/sound.h"
#include "afu/space/gfx.h"
#include "afu/space/lists.h"
#include "afu/space/models.h"
#include "afu/space/levels.h"
#include "afu/space/small.h"

#include <cstring>

#include "afu/space/ai.h"
#include "afu/space/camera.h"
#include "afu/space/damage.h"
#include "afu/space/math3d.h"
#include "afu/space/render3d.h"
#include "afu/space/scanner.h"
#include "afu/space/stars.h"
#include "afu/space/weapons.h"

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
    sound_by_id(m, fallback, std::int32_t(0x3f), std::uint8_t(0));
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
    unpack_picture(m, m.r32(anim + 0x14), m.r32(anim + 0x18), m.r32(anim + 4 * m.r32(r + 0x14) + 0x1c), m.r32(r + 0x18));  // 0x333ad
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
    free_anim_texture(m, fallback, m.r32(m.r32(ship + 0x70c) + 0x30));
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
    free_anim_texture(m, fallback, anim());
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
    acquire_target(m, fallback, m.r32(m.r32(m.g(0x211380)) + 0xc));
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

void detonation_countdown(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t esp) {
  auto clock = [&] { return std::int32_t(m.r32(m.g(0x159554))); };
  if (std::int32_t(m.r32(ship + 0x7a8)) < clock()) {
    m.w8(ship + 0x2a, m.r8(ship + 0x2a) | 8);
    destroy_ship(m, fallback, ship, esp - 0x28 - 0x10);  // 4 registers, 0x10 of locals, argument, return
    return;
  }
  const std::int32_t left = std::int32_t(m.r32(ship + 0x7a8)) - clock();
  if (left % 0x123 > 0x24) return;
  const std::uint32_t log = m.r32(ship + 0x1c);
  static const std::uint32_t texts[7] = {0xf9b86, 0, 0xf9b6b, 0, 0xf9b50, 0, 0xf9b35};  // 1, 3, 5, 7 seconds
  const std::uint32_t k = std::uint32_t(left / 0x123 - 1);
  if (k < 7 && texts[k] != 0) log_message(m, fallback, log, m.g(texts[k]));
}

void start_explosion(Mem& m, Fallback& fallback, std::uint32_t object) {
  if (m.r8(object + 0x708) != 0) return;
  m.w8(object + 0x28, m.r8(object + 0x28) | 8);
  m.w8(object + 0x28, m.r8(object + 0x28) | 0x10);
  const std::uint32_t pick = random_below(m, 3);
  const std::uint32_t anim = new_anim_texture(m, fallback, m.r32(m.g(0x210d78) + 4 * pick), m.g(0xf9570));
  m.w32(m.r32(object + 0x704) + 0x30, anim);
  if (m.r32(m.r32(object + 0x704) + 0x30) == 0) {
    fallback.call(0x27eac, {m.g(0xf95b0), m.g(0xf958d), m.g(0xf957d), 0xc3});  // MonoPrint "ERROR: ..."
    m.w8(object + 0x708, 0);
    return;
  }
  attach_anim_texture(m, m.r32(m.r32(object + 0x704) + 0xb0), m.r32(m.r32(object + 0x704) + 0x30), m.g(0xf95cd));  // "BOOM.LBM"
  const std::uint32_t n = random_below(m, 4);
  m.w8(m.g(0xf9564), std::uint8_t(n + 0x30));  // "nEXPLO.MAC"
  const std::uint32_t volume = effects_volume(m);
  play_sound(m, fallback, m.g(0xf9564), std::int32_t(2), 8, std::uint8_t(1), volume);
  for (std::uint32_t k = 0; k < 3; ++k) m.w32(m.r32(object + 0x704) + 4 + 4 * k, m.r32(object + 0x12c + 4 * k));
  m.w8(object + 0x708, 1);
}

void shield_hit(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t side, std::int32_t shield) {
  if (m.r32(ship + 0x70c) == 0 || m.r8(ship + 0x710) != 0) return;
  m.w8(ship + 0x28, m.r8(ship + 0x28) | 8);
  const std::uint32_t record = m.r32(ship + 0x564);
  for (std::uint32_t k = 0; k < 3; ++k) m.w32(m.r32(ship + 0x70c) + 4 + 4 * k, m.r32(ship + 0x12c + 4 * k));
  if (std::int32_t(m.r32(m.r32(record + 0x20) + std::uint32_t(shield * 0x9c) + 0x30)) <= 0) return;
  const std::uint32_t anim = new_anim_texture(m, fallback, m.r32(m.r32(ship + 0x70c) + 0x2c), m.g(0xfc90c));
  m.w32(m.r32(ship + 0x70c) + 0x30, anim);
  if (m.r32(m.r32(ship + 0x70c) + 0x30) == 0) {
    fallback.call(0x27eac, {m.g(0xfc949), m.g(0xfc928), m.g(0xfc913), 0x92});  // MonoPrint "ERROR: ..."
    return;
  }
  const std::uint32_t volume = effects_volume(m);
  play_sound(m, fallback, m.g(0xfc966), std::int32_t(2), 8, std::uint8_t(1), volume);  // "SHELDHT2.MAC"
  push_camera_request(m, fallback, ship, 3, std::int32_t(m.r32(ship + 0xc8) | 0x8000));
  attach_anim_texture(m, m.r32(m.r32(ship + 0x70c) + 0xb0), m.r32(m.r32(ship + 0x70c) + 0x30), m.g(0xfc973));  // "SHIELD.LBM"
  if (std::int32_t(m.r32(ship + 0x15)) >> 24 == 2 && std::int32_t(game_rand(m)) < 0x4000) {
    m.w8(m.g(0x20f6e8), 0x20);
    m.w8(m.g(0x20f6e9), 0x10);
    m.w8(m.g(0x20f6ea), 0x10);
    m.w8(m.g(0x20f8ec), 0);
    m.w8(m.g(0x20f8ed), 0);
    m.w8(m.g(0x20f8ee), 0);
    fallback.call(0x33bda, {m.g(0x20f6e8), 1, 0});
    fallback.call(0x33bda, {m.g(0x20f6e8), 1, 0xac});
  }
  m.w32(m.r32(m.r32(ship + 0x70c) + 0x2c) + 0x10, 0);
  m.w32(m.r32(ship + 0x70c) + 0x1c, side);
  m.w8(ship + 0x710, 1);
}

namespace {
// strcpy / strcat (0xb14f9 / 0xb151e) in guest memory.
void guest_strcpy(Mem& m, std::uint32_t dst, std::uint32_t src) {
  for (;; ++dst, ++src) {
    const std::uint8_t c = m.r8(src);
    m.w8(dst, c);
    if (c == 0) break;
  }
}
void guest_strcat(Mem& m, std::uint32_t dst, std::uint32_t src) {
  while (m.r8(dst) != 0) ++dst;
  guest_strcpy(m, dst, src);
}
}  // namespace

void destroy_ship(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t frame) {
  auto clock = [&] { return m.r32(m.g(0x159554)); };
  auto kind_of = [&](std::uint32_t o) { return std::int32_t(m.r32(o + 0x15)) >> 24; };
  const std::uint32_t name = frame - 0x74, ext = frame - 0x7c, path = frame - 0x8c, event = frame - 0x58;
  bool waits = false;  // event 7
  float scale = 0.0f;
  if (ship == 0 || (m.r8(ship + 0x28) & 0x80) || m.r32(ship + 0x24) != 0) return;
  request_camera(m, ship, 0xc);
  if (m.r32(ship + 0x110) != 0) {
    std::uint32_t mat = m.r32(m.r32(m.r32(m.r32(ship + 0xc4) + 0x18) + 8) + 0xc);
    for (std::int32_t i = 0; i < std::int32_t(m.r32(ship + 0x118)); ++i) {
      if (mat != 0) m.w32(mat + 4, 0);
      mat += 0x24;
    }
    m.w32(ship + 0x110, 0);
  }
  if (kind_of(ship) == 2) {
    if (m.r32(ship + 0x548) != 0 && !(m.r8(ship + 0x28) & 0x80)) ship_event(m, fallback, m.r32(ship + 0x548), 7, frame - 0xac - 0xc);
    for (std::uint32_t i = 0; i < m.r32(m.r32(m.g(0x211380))); ++i) {
      const std::uint32_t e = m.r32(m.r32(m.g(0x211380)) + 0x10 + 4 * i);
      if (kind_of(e) == 9) cloak_step(m, e, true);  // 0x7cb69
    }
  } else if (m.r32(ship + 0xcc) != 0 && m.r32(ship + 0xd0 + 0xb * 4) != 0) {
    const std::uint32_t flags = m.r32(ship + 0x564) + 0xc0;
    const std::uint32_t mask = 1u << 0xb;
    if (!(m.r32(flags + 8) & mask)) {
      m.w32(flags + 8, m.r32(flags + 8) | mask);
      m.w8(event, 2);
      m.w32(event + 4, m.r32(ship + 0xcc));
      m.w32(event + 8, 0xffffffff);
      m.w32(event + 0xc, 0);
      m.w32(event + 0x10, 0xffffffff);
      m.w32(event + 0x14, 0xffffffff);
      const std::uint32_t script = m.r32(ship + 0xd0 + 0xb * 4);
      std::uint32_t result = 0;
      if (m.r32(script) != 0) {
        result |= fallback.call(0xa5939, {event, m.r32(script)});  // EvaluateCondition
        if ((result & 0xffff5fff) == 0) fallback.call(0xa27a7, {event, m.r32(script + 4)});  // RunResults
      } else {
        fallback.call(0xa27a7, {event, m.r32(script + 4)});
      }
      if (std::int32_t(m.r32(m.g(0x211581))) >> 24 == 7) waits = true;
      script_effects(m, fallback);
      const std::uint32_t player = m.r32(m.r32(m.g(0x211380)) + 0xc);
      if (!(m.r8(m.r32(player + 0xcc) + 4) & 0x20) && !(m.r8(m.r32(m.r32(m.g(0x211380)) + 0xc) + 0x28) & 0x80) &&
          m.r32(ship + 0x7a8) == 0) {
        request_camera(m, ship, 0xc);
        m.w32(ship + 0x7a8, clock() + 0xb5e);
        fallback.note("a ship's script starts its self-destruct, 10 s");
        return;
      }
      if (waits && m.r32(ship + 0x7c4) == 0) {
        request_camera(m, ship, 0xc);
        m.w32(ship + 0x7c4, clock() + 0x5af);
        return;
      }
    }
  }
  if (m.r8(ship + 0x29) & 0x10) {
    guest_strcpy(m, name, m.r32(m.g(0x165840) + 4 * std::uint32_t(kind_of(ship))));
  } else {
    guest_strcpy(m, name, m.g(0xf9987));  // "generic"
    const std::uint32_t player = m.r32(m.r32(m.g(0x211380)) + 0xc);
    scale = float(double(m.rf(ship + 0x2c)) / double(m.rf(player + 0x2c)));
  }
  guest_strcpy(m, ext, m.g(0xf998f));  // ".pc1"
  const std::uint32_t debris = fallback.call(0x276ec, {0x430, m.g(0xf99a4), m.g(0xf9994), 0x29d});  // AllocZeroed
  push_camera_request(m, fallback, ship, 2, std::int32_t(m.r32(ship + 0xc8) | 0x40000));
  m.w32(ship + 0x24, 1);
  if (m.r32(ship + 0xcc) != 0) {
    m.w8(m.r32(ship + 0xcc) + 4, m.r8(m.r32(ship + 0xcc) + 4) & 0xdf);
    m.w32(m.r32(ship + 0xcc) + 0x104, 2);
  }
  start_explosion(m, fallback, ship);
  sound_by_id(m, fallback, std::int32_t(0x70), std::uint8_t(1));
  const std::uint32_t palette = m.r32(m.r32(m.r32(ship + 0xc4) + 0x18) + 4);
  for (std::uint32_t i = 0; i < 6; ++i) {
    m.w8(ext + 3, std::uint8_t('1' + i));
    guest_strcpy(m, path, name);
    guest_strcat(m, path, ext);
    std::uint32_t data = load_model(m, fallback, frame - 0xac - 8, path);  // 0xba4a4
    if (data == 0) {
      guest_strcpy(m, name, m.g(0x16586c));  // "DAMAGE"
      guest_strcpy(m, path, m.g(0x16586c));
      guest_strcat(m, path, m.g(0xf99ab));
      data = load_model(m, fallback, frame - 0xac - 8, path);  // 0xba4a4
      if (data == 0) {
        fallback.call(0x27eac, {m.g(0xf99c8), m.g(0xf99b0)});
        fallback.call(0x27eac, {m.g(0xf99dc), m.g(0xf99cc), 0x2c1});
        const std::uint32_t where = fallback.call(0x12e60, {});
        fallback.call(0x1422c, {0, m.g(0xf9a00), where});  // "No default damage file."
      }
    }
    const std::uint32_t piece = debris + i * 0x7c, v = debris + i * 0xc;
    const std::uint32_t t = fallback.call(0x276ec, {0x68, m.g(0xf9a28), m.g(0xf9a18), 0x2c4});
    m.w32(t, 0x5b8d8);
    m.w32(t + 4, palette);
    m.w32(t + 8, data);
    m.w32(t + 0x34, 0);
    m.w32(t + 0x38, 0);
    m.w32(t + 0x3c, data);
    m.w32(piece + 0x18, t);
    const std::uint32_t mats = m.r32(m.r32(m.r32(ship + 0xc4) + 0x18) + 8);
    if (m.r32(mats + 0xc) != 0) {
      m.w32(m.r32(m.r32(piece + 0x18) + 8) + 0xc, m.r32(m.r32(m.r32(m.r32(ship + 0xc4) + 0x18) + 8) + 0xc));
    } else {
      fallback.call(0x27eac, {m.g(0xf9a3d), m.g(0xf9a30)});
      fallback.call(0x27eac, {m.g(0xf9a51), m.g(0xf9a41), 0x2d7});
      const std::uint32_t where = fallback.call(0x12e60, {});
      fallback.call(0x1422c, {0, m.g(0xf9a75), where});  // "No material."
    }
    for (std::uint32_t k = 0; k < 3; ++k) m.w32(v + 0x3d8 + 4 * k, random_below(m, 0xa80) - 0x564);
    for (std::uint32_t k = 0; k < 3; ++k) m.w32(v + 0x390 + 4 * k, m.r32(ship + 0x150 + 4 * k));
    for (std::uint32_t k = 0; k < 3; ++k) m.w32(v + 0x300 + 4 * k, m.r32(ship + 0x12c + 4 * k));
    for (std::uint32_t k = 0; k < 3; ++k) {
      const double push = double(m.rf(ship + 0x138 + 4 * k)) * double(m.rf(m.g(0xf9a82)));
      const std::int32_t r = std::int32_t(random_below(m, 500));
      m.wf(v + 0x348 + 4 * k, float((double(r) + m.rd(m.g(0xf9a86))) + push));
    }
    place_object(m, piece, ship + 0x12c);
    turn_object(m, piece, m.r32(v + 0x390), m.r32(v + 0x394), m.r32(v + 0x398));
    std::uint32_t scale_bits;
    std::memcpy(&scale_bits, &scale, 4);
    if (scale_bits & 0x7fffffff) scale_model(m, piece, scale);  // 0x96c73
    if (m.r32(m.g(0x167744)) == 7) {
      NativePipeline pipeline(m, fallback);
      render_object(m, pipeline, piece);
    }
    const std::uint32_t slot = debris + i * 4 + 0x2e8;
    m.w32(slot, create_entity(m, fallback, frame - 0xac - 8, m.g(0xf9a8e)));  // 0x95298 "bboard"
    const std::uint32_t pick = random_below(m, 3);
    const std::uint32_t anim = new_anim_texture(m, fallback, m.r32(m.g(0x210d78) + 4 * pick), m.g(0xf9a95));
    m.w32(m.r32(slot) + 0x30, anim);
    m.w8(m.r32(slot) + 1, 0);
    const std::uint32_t r = random_below(m, 0x246);
    m.w32(m.r32(slot) + 0x28, clock() + r);
    attach_anim_texture(m, m.r32(m.r32(slot) + 0xb0), m.r32(m.r32(slot) + 0x30), m.g(0xf9a9f));  // "BOOM.LBM"
    for (std::uint32_t k = 0; k < 3; ++k) m.w32(m.r32(slot) + 4 + 4 * k, m.r32(v + 0x300 + 4 * k));
  }
  m.w32(debris + 0x424, clock() + 0x246);
  m.w32(debris + 0x428, clock() + 0xb5e);
  m.w32(debris + 0x420, m.r32(ship + 0x118));
  m.w32(debris + 0x42c, ship);
  m.w32(m.g(0x210d88), list_push_front(m, fallback, m.r32(m.g(0x210d88)), debris));  // 0x2b4c5
  sound_later(m, fallback, std::int32_t(0x6c), std::int32_t(0x246), std::uint8_t(0));
  sound_later(m, fallback, std::int32_t(0x6d), std::int32_t(0x369), std::uint8_t(0));
  sound_later(m, fallback, std::int32_t(0x6e), std::int32_t(0x48c), std::uint8_t(1));
  sound_later(m, fallback, std::int32_t(0x6f), std::int32_t(0x5af), std::uint8_t(0));
  m.w8(ship + 0x28, m.r8(ship + 0x28) | 0x80);
  if ((m.r8(ship + 0x2a) & 8) && m.r32(ship + 0x548) != 0) {
    const std::uint32_t target = m.r32(m.r32(ship + 0x548) + 0x564);
    std::uint32_t side = hit_side(m, ship, m.r32(ship + 0x548) + 0x12c);
    if (kind_of(m.r32(ship + 0x548)) != 2) {
      if (side == 6) side = 5;
      else if (side == 7) side = 1;
    }
    float a[3], b[3];
    m.rfv(ship + 0x12c, a, 3);
    m.rfv(m.r32(ship + 0x548) + 0x12c, b, 3);
    const float d = distance(a, b);
    const std::int32_t half = truncate_to_int(double(d)) >> 1;
    const std::uint32_t strength = std::uint32_t(ship_condition(m, m.r32(ship + 0x564)));
    const std::uint32_t amount = std::uint32_t(range_damage(m, half, std::int32_t(strength << 6)));
    // 6d830's frame: below 0xac of locals, 3 arguments, the return address and 4 registers.
    for (int k = 0; k < 3; ++k) shield_damage(m, fallback, target, std::int32_t(side), std::int32_t(amount), frame - 0xac - 0x10 - 0x10);
  }
  log_message(m, fallback, m.r32(ship + 0x1c), m.g(0xf9aa8));  // "SHIP DESTROYED"
  mark_class(m, std::uint8_t(m.r32(ship + 0x1c)));  // 0x92c7f
}

std::uint32_t new_anim_texture(Mem& m, Fallback& fallback, std::uint32_t animation, std::uint32_t file) {
  if (m.r32(animation) != 0x53505254) {
    fallback.call(0x27eac, {m.g(0xfc053), m.g(0xfc039), m.g(0xfc024), 0x165});  // MonoPrint "ERROR: ..."
    return 0;
  }
  const std::uint32_t t = fallback.call(0x276ec, {0x20, file, m.g(0xfc070), 0x16a});  // AllocZeroed
  if (m.r8(animation + 0x84) != 0) {
    m.w32(t + 0x18, fallback.call(0x276ec, {m.r32(animation + 0x14) * m.r32(animation + 0x18) + 0x14, m.g(0xfc09a), m.g(0xfc085), 0x16e}));
    m.w8(t + 0x1c, 1);
  } else {
    m.w32(t + 0x18, 0);
    m.w8(t + 0x1c, 0);
  }
  if (t == 0) {
    fallback.call(0x27eac, {m.g(0xfc0a1)});  // "Could not create ANIMTEXTURE struct!"
    return 0;
  }
  m.w32(t + 8, fallback.call(0x276ec, {0x1c, file, m.g(0xfc0c8), 0x17d}));
  if (m.r32(t + 8) == 0) {
    fallback.call(0x27eac, {m.g(0xfc0dd)});
    fallback.call(0x27714, {t, m.g(0xfc104), 0x182});  // Free
    return 0;
  }
  m.w32(t, animation);
  m.w32(t + 0xc, 0);
  m.w32(t + 0x14, 0);
  m.w32(t + 0x10, 0);
  m.w32(m.r32(t + 8), 0);
  m.w32(m.r32(t + 8) + 4, 0);
  m.w32(m.r32(t + 8) + 8, 0);
  m.w32(m.r32(t + 8) + 0xc, m.r32(animation + 0x14));
  m.w32(m.r32(t + 8) + 0x10, m.r32(animation + 0x18));
  m.w32(m.r32(t + 8) + 0x14, m.r32(m.r32(t) + 0x1c));
  return t;
}

void free_anim_texture(Mem& m, Fallback& fallback, std::uint32_t texture) {
  if (texture == 0) {
    fallback.call(0x27eac, {m.g(0xfc166)});  // "Tried to free a null texture!"
    return;
  }
  if (m.r32(texture + 0x18) != 0) fallback.call(0x27714, {m.r32(texture + 0x18), m.g(0xfc185), 0x1eb});
  if (m.r32(texture + 8) != 0) fallback.call(0x27714, {m.r32(texture + 8), m.g(0xfc19a), 0x1ee});
  m.w32(texture + 8, 0);
  fallback.call(0x27714, {texture, m.g(0xfc1af), 0x1f2});
}

std::uint32_t find_material(Mem& m, std::uint32_t list, std::uint32_t name) {
  for (std::uint32_t mat = m.r32(list + 0xc); m.r32(mat + 0xc) != 0; mat += 0x24) {
    std::uint32_t k = 0;
    while (m.r8(mat + 0x10 + k) == m.r8(name + k) && m.r8(name + k) != 0) ++k;
    if (m.r8(mat + 0x10 + k) == m.r8(name + k)) return mat;
  }
  return 0;
}

bool attach_anim_texture(Mem& m, std::uint32_t object, std::uint32_t texture, std::uint32_t name) {
  const std::uint32_t mat = find_material(m, m.r32(m.r32(object + 0x18) + 8), name);
  if (mat == 0) return false;
  m.w32(texture + 0xc, m.r32(mat + 0xc));
  m.w32(texture + 4, mat + 0xc);
  m.w32(m.r32(texture + 4), m.r32(texture + 8));
  return true;
}

void wreck_frame(Mem& m, Fallback& fallback, std::uint32_t esp) {
  auto clock = [&] { return std::int32_t(m.r32(m.g(0x159554))); };
  auto si = [&](std::uint32_t a) { return std::int32_t(m.r32(a)); };
  const std::uint32_t frame = esp - 0x10;
  const double dt = double(m.rf(m.g(0x210e00)));
  std::uint32_t node = m.r32(m.g(0x210d88));
  while (node != 0) {
    const std::uint32_t w = m.r32(node);
    for (std::uint32_t i = 0; i < 6; ++i) {
      const std::uint32_t v = w + i * 0xc, piece = w + i * 0x7c, slot = w + i * 4 + 0x2e8;
      for (std::uint32_t k = 0; k < 3; ++k)
        m.w32(v + 0x390 + 4 * k, std::uint32_t(si(v + 0x390 + 4 * k) + truncate_to_int(double(si(v + 0x3d8 + 4 * k)) * dt)));
      for (std::uint32_t k = 0; k < 3; ++k)
        m.wf(v + 0x300 + 4 * k, float(dt * double(m.rf(v + 0x348 + 4 * k)) + double(m.rf(v + 0x300 + 4 * k))));
      place_object(m, piece, v + 0x300);
      turn_object(m, piece, m.r32(v + 0x390), m.r32(v + 0x394), m.r32(v + 0x398));
      if (m.r32(m.g(0x167744)) == 7) {
        NativePipeline pipeline(m, fallback);
        render_object(m, pipeline, piece);
      }
      if (m.r8(m.r32(slot) + 1) == 0) {
        if (si(m.r32(slot) + 0x28) < clock()) {
          m.w8(m.r32(slot) + 1, 1);
          sound_later(m, fallback, std::int32_t(0x6e), std::int32_t(0x48), std::uint8_t(1));
        }
      } else if (m.r32(m.r32(slot) + 0x30) != 0) {
        if (animate_texture(m, fallback, m.r32(m.r32(slot) + 0x30)) == 0) {
          free_anim_texture(m, fallback, m.r32(m.r32(slot) + 0x30));
          m.w32(m.r32(slot) + 0x30, 0);
        } else {
          for (std::uint32_t k = 0; k < 3; ++k) m.w32(m.r32(slot) + 4 + 4 * k, m.r32(v + 0x300 + 4 * k));
          drift_effect(m, m.r32(slot));
          if (m.r32(m.g(0x167744)) == 7) {
            NativePipeline pipeline(m, fallback);
            render_object(m, pipeline, m.r32(m.r32(slot) + 0xb0));
          }
        }
      }
    }
    if (si(w + 0x424) < clock()) {
      std::uint32_t mat = m.r32(m.r32(m.r32(w + 0x18) + 8) + 0xc);
      if (mat != 0) {
        for (std::uint32_t i = 0; i < m.r32(w + 0x420); ++i) {
          if (mat == 0 || si(mat + 4) >= 0x3dde) m.w32(mat + 4, 0x4000);
          else m.w32(mat + 4, std::uint32_t(si(mat + 4) + 0x222));
          mat += 0x24;
        }
      }
    }
    if (!(si(w + 0x428) < clock())) {
      node = m.r32(node + 8);
      continue;
    }
    std::int32_t kind = std::int32_t(m.r32(m.r32(w + 0x42c) + 0x15)) >> 24;
    const std::uint32_t keep = kind_shared(m, std::uint32_t(kind)) & 0xff;
    if (kind == 5 || kind == 4 || kind == 8) kind = 5;
    for (std::uint32_t i = 0; i < 6; ++i) {
      free_entity(m, fallback, m.r32(w + i * 4 + 0x2e8), keep != 0);  // 0x95500
      m.w32(w + i * 4 + 0x2e8, 0);
      if (keep == 0) {
        m.w32(m.r32(m.r32(w + i * 0x7c + 0x18) + 8) + 0xc, 0);
        fallback.call(0xba96c, {m.r32(m.r32(w + i * 0x7c + 0x18) + 8)});
      }
      fallback.call(0x27714, {m.r32(w + i * 0x7c + 0x18), m.g(0xf9ab7), 0x3a1});  // Free
    }
    const std::uint32_t list = m.r32(m.g(0x211380));
    if (m.r32(list + 4) == m.r32(w + 0x42c)) cycle_target(m, fallback, 1);  // 0x951c1
    if (m.r32(m.r32(m.g(0x211380))) == 1) {
      m.w32(m.r32(m.g(0x211380)) + 4, 0);
      m.w32(m.r32(m.r32(m.g(0x1896a4)) + 0x98) + 0x30, 0);
      m.w32(m.r32(m.r32(m.g(0x1896a4)) + 0x98) + 0x34, 0);
      m.w8(m.g(0x210e04), 1);
    }
    static const std::uint8_t voice[10] = {0x50, 0x54, 0, 0x53, 0x4f, 0x51, 0, 0x52, 0, 0x53};
    const std::uint8_t what = m.r8(m.r32(w + 0x42c) + 0x18);
    if (what < 10 && voice[what] != 0 && !((what == 0 || what == 4) && m.r8(m.g(0x167f90)) == 0))
      sound_by_id(m, fallback, std::int32_t(voice[what]), std::uint8_t(1));
    const std::uint32_t obj = m.r32(w + 0x42c);
    if (m.r32(obj + 0xcc) != 0 && m.r32(m.r32(obj + 0xcc) + 0x44) != 0) {
      const std::uint32_t rec = frame - 0x3c;
      m.w8(rec, 6);
      m.w32(rec + 4, m.r32(m.r32(w + 0x42c) + 0xcc));
      m.w32(rec + 8, 0xffffffff);
      m.w32(rec + 0xc, 0);
      m.w32(rec + 0x10, 0xffffffff);
      m.w32(rec + 0x14, 0xffffffff);
      kill_event(m, fallback, rec);  // 0x76fb9
    }
    remove_ship(m, fallback, m.r32(w + 0x42c));  // 0x945f9
    m.w32(w + 0x42c, 0);
    if (kind == 2) {
      fallback.call(0x23940, {2, 3});
      m.w32(m.r32(m.g(0x211380)) + 0xc, 0);
      m.w32(m.g(0x210ae8), 0x1fe);
      m.w32(m.g(0x210df8), 1);
    }
    node = m.r32(node + 8);
    m.w32(m.g(0x210d88), list_remove(m, fallback, m.r32(m.g(0x210d88)), w));  // 0x2b76f
    fallback.call(0x27714, {w, m.g(0xf9ac7), 0x3f1});
  }
}

void self_destruct_countdown(Mem& m, Fallback& fallback, std::uint32_t esp) {
  const std::uint32_t at = m.g(0x210d8c), clk = m.g(0x159554);
  const std::uint32_t buf = esp - 0x24;  // the original's ebp - 0x14
  const float left = float(double(float(std::int32_t(m.r32(at) - m.r32(clk)))) / m.rd(m.g(0xf9af7)));
  std::uint32_t lo, hi;
  {
    const double d = left;
    std::uint64_t bits;
    std::memcpy(&bits, &d, 8);
    lo = std::uint32_t(bits);
    hi = std::uint32_t(bits >> 32);
  }
  if (!(double(left) >= m.rd(m.g(0xf9aff))))
    fallback.call(0xb0b03, {buf, m.g(0xf9b0f), lo, hi});  // "0%02.05f"
  else
    fallback.call(0xb0b03, {buf, m.g(0xf9b07), lo, hi});  // "%03.05f"
  if (std::int32_t(m.r32(clk)) > std::int32_t(m.r32(at))) {
    const std::uint32_t player = m.r32(m.r32(m.g(0x211380)) + 0xc);
    m.w8(player + 0x2a, m.r8(player + 0x2a) | 8);
    destroy_ship(m, fallback, m.r32(m.r32(m.g(0x211380)) + 0xc), esp - 0x30 - 0x10);  // 0x7b1c7
    m.w32(at, 0);
    fallback.call(0xb0b03, {buf, m.g(0xf9b18), 0});  // "%08d"
  }
  auto between = [&](std::uint32_t a, std::uint32_t b) { return left < m.rf(m.g(a)) && left > m.rf(m.g(b)); };
  if (between(0xf9b1d, 0xf9b21)) sound_later(m, fallback, std::int32_t(0x58), std::int32_t(0x123), std::uint8_t(0));
  if (between(0xf9b25, 0xf9b29)) sound_by_id(m, fallback, std::int32_t(0x57), std::uint8_t(0));
  if (between(0xf9b2d, 0xf9b31)) sound_by_id(m, fallback, std::int32_t(0x59), std::uint8_t(0));
  if (m.r32(m.g(0x210e18)) != 3 || m.r32(m.g(0x167744)) != 7) return;
  const std::uint32_t glyphs = m.r32(m.r32(m.g(0x1896a4)) + 0xc);
  for (std::uint32_t i = 0; i < 8; ++i) {
    const std::int8_t digit = std::int8_t(m.r8(buf + i) - 0x30);
    m.w8(buf + i, std::uint8_t(digit));
    if (digit >= 0 && digit <= 9)
      draw_sprite(m, 0x96 + 0xe * i, 0x1b7, m.r32(glyphs + 4 * std::uint32_t(std::int32_t(digit)) + 0x1cc));
    else
      draw_sprite(m, 0x96 + 0xe * i, 0x1b7, m.r32(glyphs + 0x200));
  }
  mark_dirty_rows(m, 0x91, 0x1aa, 0xff, 0x1be);  // 0x345ba
}

void hide_submesh(Mem& m, std::uint32_t model, std::int32_t index) {
  const std::int32_t count = std::int32_t(m.r32(model + 4));
  if (count < 0) {
    if (index >= -count || index < 0) return;
    m.w8(m.r32(m.r32(model + 0x28)) + std::uint32_t(index), 1);
  } else {
    if (index >= count || index < 0) return;
    m.w8(m.r32(model + 0x28) + std::uint32_t(index), 1);
  }
}

void show_submesh(Mem& m, std::uint32_t model, std::int32_t index) {
  const std::int32_t count = std::int32_t(m.r32(model + 4));
  if (count < 0) {
    if (index >= -count || index < 0) return;
    m.w8(m.r32(m.r32(model + 0x28)) + std::uint32_t(index), 1);
  } else {
    if (index >= count || index < 0) return;
    m.w8(m.r32(model + 0x28) + std::uint32_t(index), 0);
  }
}

void cloak_step(Mem& m, std::uint32_t ship, bool uncloak) {
  if (m.r32(ship + 0x110) != 0) return;
  const std::int32_t st = std::int32_t(m.r32(ship + 0x7e4));
  if (st < 0 || st > 6) m.w32(ship + 0x7e4, 0);
  const std::uint32_t clk = m.g(0x159554);
  if (std::int32_t(m.r32(ship + 0x7e8)) > std::int32_t(m.r32(clk))) return;
  request_camera(m, ship, 0xc);  // 0x8f3d6
  m.w32(ship + 0x7e8, std::uint32_t(std::int32_t(m.r32(clk) + 0x91) >> 1));
  const std::uint32_t model = m.r32(m.r32(m.r32(ship + 0xc4) + 0x18) + 8);
  if (!uncloak) {
    if (m.r32(ship + 0x7e4) == 6) {
      m.w8(ship + 0x2b, m.r8(ship + 0x2b) & 0xef);
      return;
    }
    const std::int32_t from = std::int32_t(m.r32(ship + 0x7e4));
    m.w32(ship + 0x7e4, std::uint32_t(from + 1));
    for (std::int32_t k = 0; k < 9; ++k) hide_submesh(m, model, k + from * 9 + 0xc);
    const std::int32_t to = std::int32_t(m.r32(ship + 0x7e4));
    for (std::int32_t k = 0; k < 9; ++k) show_submesh(m, model, k + to * 9 + 0xc);
  } else {
    if (m.r32(ship + 0x7e4) == 0) {
      m.w8(ship + 0x2b, m.r8(ship + 0x2b) & 0xef);
      return;
    }
    const std::int32_t from = std::int32_t(m.r32(ship + 0x7e4));
    m.w32(ship + 0x7e4, std::uint32_t(from - 1));
    for (std::int32_t k = 0; k < 9; ++k) hide_submesh(m, model, k + from * 9 + 0xc);
    const std::int32_t to = std::int32_t(m.r32(ship + 0x7e4));
    for (std::int32_t k = 0; k < 9; ++k) show_submesh(m, model, k + to * 9 + 0xc);
  }
  m.w8(ship + 0x2b, m.r8(ship + 0x2b) | 0x10);
}

void redraw_space_screen(Mem& m, Fallback& fallback) {
  fallback.call(0x237a0, {0x7fff});
  fallback.call(0x14964, {0});
  const std::int32_t view = std::int32_t(m.r32(m.g(0x167744)));
  if (view == 9) {
    fallback.call(0x1499c, {m.g(0xf8f0a), 0x21});
  } else if (view == 7) {
    fallback.call(0x1499c, {m.g(0xf8f15), 0x21});
    const std::uint32_t x0 = m.r32(m.g(0x16838c)), y0 = m.r32(m.g(0x168390));
    const std::uint32_t x1 = m.r32(m.g(0x168394)) - 1, y1 = m.r32(m.g(0x168398)) - 1;
    clear_rows(m, std::int32_t(x0), std::int32_t(y0), std::int32_t(x1), std::int32_t(y1), 0);  // 0x14a94
    mark_dirty_rows(m, std::int32_t(m.r32(m.g(0x16838c))), std::int32_t(m.r32(m.g(0x168390))),
                    std::int32_t(m.r32(m.g(0x168394)) - 1), std::int32_t(m.r32(m.g(0x168398)) - 1));  // 0x345ba
  }
  mark_dirty_rows(m, 0, 0, 0x27f, 0x1df);
  m.w8(m.g(0x210e04), 1);
}

void passage_frame(Mem& m, Fallback& fallback, std::uint32_t obj, std::uint32_t esp) {
  if (std::int32_t(m.r32(obj + 0x7cc)) > std::int32_t(m.r32(m.g(0x159554)))) return;
  m.w32(obj + 0x7cc, m.r32(m.g(0x159554)) + 0x12);
  m.w32(obj + 0x150, m.r32(obj + 0x150) + 0x10);
  auto player = [&] { return m.r32(m.r32(m.g(0x211380)) + 0xc); };
  float p[3], q[3];
  for (int k = 0; k < 3; ++k) {
    p[k] = m.rf(obj + 0x12c + 4 * k);
    q[k] = m.rf(player() + 0x12c + 4 * k);
  }
  if (double(distance(p, q)) >= m.rd(m.g(0xfd1a7))) return;  // 0xb81ec; 5000.0
  const std::uint32_t pl = player();
  if (m.r32(pl + 0x24) != 0) return;
  fallback.call(0x23940, {2, 2});
  const std::uint32_t buf = esp - 0x10 - 0x18;
  fallback.call(0x19dc1, {0x13, buf});
  fallback.call(0x1a1c6, {buf});
  if (m.r8(m.g(0x18955b)) == 0) fallback.call(0xc0a56, {3});
  redraw_space_screen(m, fallback);  // 0x77265
  fallback.call(0x148f8, {});
  mark_dirty_rows(m, 0, 0, std::int32_t(m.r32(m.g(0x105340)) - 1), std::int32_t(m.r32(m.g(0x105344)) - 1));  // 0x345ba
  m.w8(m.g(0x210e04), 1);
  set_system_levels(m, fallback, 0, 0x100e, 1);  // 0x6ed42
  m.wf(pl + 0x12c, float(double(m.rf(obj + 0x12c)) + double(m.rf(m.g(0xfd1af)))));
  m.w32(pl + 0x130, m.r32(obj + 0x130));
  m.w32(pl + 0x134, m.r32(obj + 0x134));
  m.w8(pl + 0x1c4, 0);
  for (std::uint32_t o : {0x144u, 0x148u, 0x14cu, 0x150u, 0x154u, 0x158u, 0x16cu}) m.w32(pl + o, 0);
  // memset 0xb1560, done here: declaring it would catch the calls inside ClearRows 0x14a94.
  for (std::uint32_t k = 0; k < 0x2d0; k += 4) m.w32(pl + 0x1c8 + k, 0);
  request_camera(m, player(), 0);  // 0x8f3d6
}

}  // namespace afu::space
