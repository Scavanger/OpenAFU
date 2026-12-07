// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/weapons.h"
#include "afu/space/sound.h"
#include "afu/space/gfx.h"
#include "afu/space/small.h"

#include <climits>
#include <cmath>
#include <cstring>

#include "afu/space/camera.h"
#include "afu/space/ai.h"
#include "afu/space/damage.h"
#include "afu/space/flight.h"
#include "afu/space/fx.h"
#include "afu/space/math3d.h"
#include "afu/space/render3d.h"
#include "afu/space/scanner.h"
#include "afu/space/stars.h"

namespace afu::space {

namespace {

// 0xb6dca + fistp on an x87 value: chopped towards zero; out of range, the integer indefinite.
std::int32_t chop(long double x) {
  const long double t = std::trunc(x);
  if (!(t >= -2147483648.0L && t <= 2147483647.0L)) return INT32_MIN;
  return std::int32_t(t);
}
std::int32_t ri(Mem& m, std::uint32_t a) { return std::int32_t(m.r32(a)); }
void wi(Mem& m, std::uint32_t a, std::int32_t v) { m.w32(a, std::uint32_t(v)); }
}  // namespace

std::uint32_t hit_side(Mem& m, std::uint32_t ship, std::uint32_t point) {
  float mat[9];
  rotation_matrix(ri(m, ship + 0x150), ri(m, ship + 0x154), ri(m, ship + 0x158), mat);
  auto bits = [](std::uint32_t b) {
    float f;
    std::memcpy(&f, &b, 4);
    return f;
  };
  const float axes[9] = {bits(0xbf3504f3), 0.0f, bits(0x3f3504f3), 0.5f, bits(0xbf3504f3), 0.5f, -0.5f, bits(0xbf3504f3), -0.5f};
  float planes[3][3];
  for (int k = 0; k < 3; ++k) transform(planes[k], axes + 3 * k, mat);
  float d[3];
  d[0] = m.rf(ship + 0x12c) - m.rf(point);
  const float dy = m.rf(ship + 0x130) - m.rf(point + 4);
  const float dz = m.rf(ship + 0x134) - m.rf(point + 8);
  d[1] = -dz;
  d[2] = dy;
  std::uint32_t side = 0;
  if (plane_side(planes[0], d) == 1) side |= 4;
  if (plane_side(planes[1], d) == 1) side |= 2;
  if (plane_side(planes[2], d) == 1) side |= 1;
  return side;
}

std::int32_t homing_step(std::int32_t a) {
  bool negative = false;
  if (a > 0x2000) {
    negative = true;
    a = 0x4000 - a;
  }
  std::int32_t step;
  if (a < 0x170) step = a;
  else step = a > 0x1000 ? 0x422 : 0x2b2;
  return negative ? -step : step;
}

std::uint32_t retarget_torpedo(Mem& m, Fallback& fallback, std::uint32_t t) {
  const std::uint32_t list = m.r32(m.g(0x211380));
  for (std::uint32_t k = 0; k < m.r32(m.r32(m.g(0x211380))); ++k) {
    const std::uint32_t s = m.r32(list + 0x10 + 4 * k);
    if (std::int32_t(m.r32(s + 0x15)) >> 24 == 2) continue;
    float sp[3], tp[3];
    m.rfv(s + 0x12c, sp, 3);
    m.rfv(t + 0x24, tp, 3);
    std::int32_t a[2];
    angles_between(sp, tp, a);
    const std::int32_t dx = (a[0] - ri(m, t + 0x3c)) & 0x3fff, dy = (a[1] - ri(m, t + 0x40)) & 0x3fff;
    if ((dx < 0x564 || dx > 0x3b4c) && (dy < 0x564 || dy > 0x3b4c)) {
      if (ri(m, m.r32(t + 0x4c) + 0x1c) == 2) sound_by_id(m, fallback, std::int32_t(0x26), std::uint8_t(0));
      return s;
    }
  }
  return 0;
}

void torpedoes(Mem& m, Fallback& fallback, std::uint32_t esp) {
  auto clock = [&] { return ri(m, m.g(0x159554)); };
  std::uint32_t seen = 0;
  for (std::uint32_t k = 0; k < 100; ++k) {
    const std::uint32_t t = m.r32(m.g(0x210e98)) + k * 0x58;
    if (m.r8(t + 1) == 0) continue;
    ++seen;
    if (ri(m, t + 0x18) > clock()) continue;
    float v[3];
    const float speed = float(double(ri(m, t + 8)) * double(m.rf(m.g(0x210e00))));
    vector_along(v, speed, ri(m, t + 0x3c), ri(m, t + 0x40));
    m.wf(t + 0x24, m.rf(t + 0x24) + v[0]);
    m.wf(t + 0x28, m.rf(t + 0x28) + v[1]);
    m.wf(t + 0x2c, m.rf(t + 0x2c) + v[2]);
    place_object(m, m.r32(t + 0x54), t + 0x24);
    float tp[3], pp[3];
    m.rfv(t + 0x24, tp, 3);
    m.rfv(m.r32(t + 0x50) + 0x12c, pp, 3);
    const std::int32_t range = truncate_to_int(distance(tp, pp));
    if (range < ri(m, t + 8)) {
      const std::uint32_t target = m.r32(t + 0x50);
      v[0] = v[0] - m.rf(target + 0x138);
      v[1] = v[1] - m.rf(target + 0x13c);
      v[2] = v[2] - m.rf(target + 0x140);
      const float reach = float(double(range) - double(m.rf(target + 0x2c)));
      if (double(length(v)) > double(reach)) {
        if (m.r8(target + 0x708) == 0) start_explosion(m, fallback, target);
        if (std::int32_t(m.r32(m.r32(t + 0x4c) + 0x15)) >> 24 == 2) sound_by_id(m, fallback, std::int32_t(0x21), std::uint8_t(0));
        std::uint32_t where = hit_side(m, m.r32(t + 0x4c), m.r32(t + 0x50) + 0x12c);
        // hit_side's last local (-0x88 of its frame, esp - 0x100 here): the y difference. 6def7
        // reads the same stack slot uninitialised for some hits, so it is left as the original's.
        m.wf(esp - 0x100, float(double(m.rf(m.r32(t + 0x4c) + 0x130)) - double(m.rf(m.r32(t + 0x50) + 0x12c + 4))));
        if (ri(m, m.r32(t + 0x50) + 0x1c) != 2) {
          if (where == 6) where = 5;
          else if (where == 7) where = 1;
        }
        if (m.r8(m.r32(t + 0x50) + 0x710) == 0) shield_hit(m, fallback, m.r32(t + 0x50), t + 0x24, std::int32_t(where));
        // 6def7's frame: below 4 registers, 0x4c of locals, 3 arguments, the return address, 4 registers.
        torpedo_damage(m, fallback, m.r32(m.r32(t + 0x50) + 0x564), std::int32_t(where), esp - 0x10 - 0x4c - 0xc - 4 - 0x10);
        m.w8(t + 1, 0);
        wi(m, m.g(0x210e90), ri(m, m.g(0x210e90)) - 1);
        continue;
      }
    }
    if (clock() > ri(m, t + 0x20) || m.r32(m.r32(t + 0x50) + 0x24) != 0) {
      m.w8(t + 1, 0);
      wi(m, m.g(0x210e90), ri(m, m.g(0x210e90)) - 1);
      if (ri(m, m.r32(t + 0x4c) + 0x1c) == 2) sound_by_id(m, fallback, std::int32_t(0x1f), std::uint8_t(0));
      continue;
    }
    {
      const std::uint32_t frame = m.r32(t + 0xc);
      wi(m, t + 0xc, ri(m, t + 0xc) + 1);
      m.w32(m.r32(t + 0x48) + 0x14, frame);
      if (ri(m, t + 0xc) >= ri(m, t + 0x10)) m.w32(t + 0xc, 0);
    }
    animate_texture(m, fallback, m.r32(t + 0x48));
    if (ri(m, m.g(0x167744)) == 7) {
      NativePipeline pipeline(m, fallback);
      render_object(m, pipeline, m.r32(t + 0x54));
    }
    if (m.r8(t) != 0 && (m.r8(m.r32(t + 0x50) + 0x28) & 0x80) == 0) {
      if (ri(m, t + 8) < 900) wi(m, t + 8, ri(m, t + 8) + 0xf);
      if (range < ri(m, t + 0x14) || clock() > ri(m, t + 0x1c)) {
        if (ri(m, t + 0x40) > 0x1000 && ri(m, t + 0x40) < 0x3000) {
          wi(m, t + 0x3c, ri(m, t + 0x3c) + 0x2000);
          wi(m, t + 0x44, ri(m, t + 0x44) + 0x2000);
          if (ri(m, t + 0x40) < 0x2000) wi(m, t + 0x40, 0x2000 - ri(m, t + 0x40));
          else wi(m, t + 0x40, 0x4000 - (ri(m, t + 0x40) - 0x2000));
          m.w32(t + 0x3c, m.r32(t + 0x3c) & 0x3fff);
          m.w32(t + 0x40, m.r32(t + 0x40) & 0x3fff);
          m.w32(t + 0x44, m.r32(t + 0x44) & 0x3fff);
        }
        float tgt[3], me[3];
        m.rfv(m.r32(t + 0x50) + 0x12c, tgt, 3);
        m.rfv(t + 0x24, me, 3);
        std::int32_t a[2];
        angles_between(tgt, me, a);
        const std::int32_t da = (a[0] - ri(m, t + 0x3c)) & 0x3fff, db = (a[1] - ri(m, t + 0x40)) & 0x3fff;
        if (ri(m, t + 8) < 0x6d6) wi(m, t + 8, ri(m, t + 8) + 0x1e);
        if (std::int32_t(m.r32(m.r32(t + 0x4c) + 0x15)) >> 24 == 2) sound_by_id(m, fallback, std::int32_t(0x25), std::uint8_t(0));
        if (da != 0 || db != 0) {
          if (!heavy_impact(m, m.r32(t + 0x50))) {
            if (range < 800) {
              wi(m, t + 0x3c, ri(m, t + 0x3c) + da);
              wi(m, t + 0x40, ri(m, t + 0x40) + db);
            } else {
              wi(m, t + 0x3c, ri(m, t + 0x3c) + homing_step(da));
              wi(m, t + 0x40, ri(m, t + 0x40) + homing_step(db));
            }
          }
          auto wide = [](std::int32_t d) { return d > 0x564 && d < 0x3b4c; };
          if (double(range) > double(m.rf(m.r32(t + 0x50) + 0x2c)) * double(m.rf(m.g(0xfbce4))) &&
              m.r8(m.g(0x210d60)) != 0 && (wide(da) || wide(db)) && m.r8(m.g(0x210d60)) != 0) {
            const std::uint32_t next = retarget_torpedo(m, fallback, t);
            if (next != 0) m.w32(t + 0x50, next);
            else m.w8(t, 0);
          }
        }
      }
    }
    if (seen >= m.r32(m.g(0x210e90))) break;
  }
}

void phaser_beams(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t esp) {
  auto clock = [&] { return std::int32_t(m.r32(m.g(0x159554))); };
  auto si = [&](std::uint32_t a) { return std::int32_t(m.r32(a)); };
  auto drop = [&](std::uint32_t beam) {
    free_anim_texture(m, fallback, m.r32(beam + 8));
    m.w32(beam + 8, 0);
    m.w32(ship + 0x594, m.r32(ship + 0x594) - 1);
  };
  const std::uint32_t target = m.r32(ship + 0x548);
  if (target == 0 || heavy_impact(m, target) || m.r32(ship + 0x110) == 0x4000) {
    for (std::uint32_t i = 0; i < m.r32(ship + 0x590); ++i) {
      const std::uint32_t beam = ship + 0x59c + i * 0x3c;
      if (m.r32(beam + 0x38) == 0) continue;
      if (m.r32(beam + 8) != 0) free_anim_texture(m, fallback, m.r32(beam + 8));
      m.w32(beam + 8, 0);
      m.w32(ship + 0x594, m.r32(ship + 0x594) - 1);
    }
    return;
  }
  if ((m.r8(ship + 0x28) & 0x80) || (m.r8(target + 0x28) & 0x80)) {
    for (std::uint32_t i = 0; i < m.r32(ship + 0x590); ++i) {
      const std::uint32_t beam = ship + 0x59c + i * 0x3c;
      if (m.r32(beam + 0x38) == 0) continue;
      if (m.r32(beam + 4) != 0) m.w32(m.r32(beam + 4) + 4, m.r32(beam + 0x2c));
      m.w32(beam + 0x34, 0);
      m.w32(beam + 0x30, 0);
      m.w32(beam + 0x38, 0);
      drop(beam);
    }
    return;
  }
  for (std::uint32_t i = 0; i < m.r32(ship + 0x590); ++i) {
    const std::uint32_t beam = ship + 0x59c + i * 0x3c;
    if (m.r32(beam + 0x38) == 0) continue;
    if (m.r32(beam + 4) == 0) {
      if (clock() > si(beam + 0x30)) {
        m.w32(beam + 0x38, 0);
        m.w32(beam + 0x34, 0);
        m.w32(beam + 0x30, 0);
        if (m.r32(beam + 0xc) != 0) m.w32(m.r32(beam + 0xc) + 0x30, 0);
        drop(beam);
      }
      continue;
    }
    const std::int32_t since = clock() - si(beam + 0x34);
    std::int32_t damage = chop(double(since) * m.rd(m.g(0xfbd3e)));
    if (damage <= 1) damage = 1;
    const std::uint32_t shield = m.r32(beam + 4);
    m.w32(shield, std::uint32_t(si(shield) - damage));
    m.w32(shield + 4, std::uint32_t(si(shield + 4) - damage));
    if (si(shield + 4) < 0) m.w32(shield + 4, 0);
    if (si(shield) < 0) m.w32(shield, 0);
    const std::uint32_t display = m.r32(shield + 0x2c);
    if (si(display + 0x30) > 0) {
      const double v = double(si(shield)) / m.rd(m.g(0xfbd46)) * double(si(display + 0x38));  // the game runs the FPU at double precision
      m.w32(display + 0x30, std::uint32_t(chop(v)));
    } else {
      m.w32(display + 0x30, 0);
    }
    if (si(shield) == 0 || si(shield + 4) == 0 || (m.r8(beam + 0x1c) != 0 && si(beam + 0x30) < clock())) {
      m.w32(shield + 4, m.r32(beam + 0x2c));
      m.w32(beam + 0x34, 0);
      m.w32(beam + 0x30, 0);
      m.w32(beam + 0x38, 0);
      drop(beam);
    }
  }
  if (m.r32(ship + 0x594) != 0) draw_phasers(m, fallback, ship, esp - 0x10 - 0x20 - 8);  // 4 registers, 0x20 of locals, argument, return
}

void emitter_offset(Mem& m, std::uint32_t ship, float* out, std::uint32_t beam) {
  float turn[12];
  rotation_matrix(std::int32_t(m.r32(ship + 0x150)), std::int32_t(m.r32(ship + 0x154)), std::int32_t(m.r32(ship + 0x158)), turn);
  float mount[3];
  m.rfv(beam + 0x10, mount, 3);
  transform(out, mount, turn);
}

bool hit_chance(Mem& m, std::int32_t range, std::int32_t speed) {
  const double c1 = m.rd(m.g(0xfbf4c)), c2 = m.rd(m.g(0xfbf54));
  const float a = float((c1 - double(range)) / c1);
  const double b = (c2 - double(speed)) / c2;
  const float ab = float(b * double(a));
  const float p = float(double(ab) * m.rd(m.g(0xfbf5c)));
  const std::int32_t roll = std::int32_t(random_below(m, 100));
  return roll < chop(p);
}

std::int32_t range_damage(Mem& m, std::int32_t range, std::int32_t power) {
  if (range > 0x2bf2) return 0;
  const std::int32_t q = (0x2bf2 - range) / 0x2ca;
  std::int32_t v = chop(double(q) + m.rd(m.g(0xfbf64)));
  v = v * v;
  v = v * power;
  return v / 0xfa;
}

void draw_phasers(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t esp) {
  auto clock = [&] { return ri(m, m.g(0x159554)); };
  const std::uint32_t frame = esp - 0x10;
  float a[3], b[3];
  m.rfv(ship + 0x12c, a, 3);
  m.rfv(m.r32(ship + 0x548) + 0x12c, b, 3);
  const std::int32_t range = chop(double(distance(a, b)));
  for (std::uint32_t i = 0; i < m.r32(ship + 0x590); ++i) {
    const std::uint32_t beam = ship + 0x59c + i * 0x3c;
    if (m.r32(beam + 0x38) != 0) {
      float o[3];
      emitter_offset(m, ship, o, beam);
      // The beam's start, as the original keeps it in its frame (-0x38): (x + o.x, y + o.z, z - o.y).
      const float from[3] = {float(double(m.rf(ship + 0x12c)) + double(o[0])), float(double(m.rf(ship + 0x130)) + double(o[2])),
                             float(double(m.rf(ship + 0x134)) - double(o[1]))};
      for (std::uint32_t k = 0; k < 3; ++k) m.wf(frame - 0x38 + 4 * k, from[k]);
      place_object(m, m.r32(beam), frame - 0x38);
      const std::uint32_t vertex = m.r32(m.r32(m.r32(m.r32(m.r32(beam) + 0x18) + 8) + 8) + 0xc);
      auto stretch_to = [&](std::uint32_t to) {
        m.wf(vertex, float(double(m.rf(to)) - double(from[0])));
        m.wf(vertex + 4, float(double(from[2]) - double(m.rf(to + 8))));
        m.wf(vertex + 8, float(double(m.rf(to + 4)) - double(from[1])));
      };
      stretch_to(m.r32(ship + 0x548) + 0x12c);
      if (m.r8(beam + 0x1c) != 0) {
        for (std::uint32_t k = 0; k < 3; ++k)
          m.wf(vertex + 4 * k, float(double(m.rf(beam + 0x20 + 4 * k)) + double(m.rf(vertex + 4 * k))));
      }
      const std::uint32_t anim = m.r32(beam + 8);
      if (ri(m, anim + 0x14) >= ri(m, m.r32(anim) + 0xc)) m.w32(anim + 0x14, 0);
      const std::int32_t step = animate_texture(m, fallback, m.r32(beam + 8));
      if (step >= 4 && m.r8(beam + 0x1c) == 0) {
        const std::int32_t speed = chop(double(m.rf(m.r32(ship + 0x548) + 0x194)));
        if (hit_chance(m, range, speed)) {
          const float t = float(double(clock() - ri(m, beam + 0x34)) * m.rd(m.g(0xfbd4e)));
          float power = float(double(ri(m, m.r32(beam + 0xc) + 0x44)) * double(t));
          if (!(double(ri(m, m.r32(beam + 0xc) + 0x30)) >= double(power))) power = float(ri(m, m.r32(beam + 0xc) + 0x30));
          const std::int32_t amount = range_damage(m, range, chop(double(power)));
          std::uint32_t side = hit_side(m, ship, m.r32(ship + 0x548) + 0x12c);
          if (ri(m, m.r32(ship + 0x548) + 0x1c) != 2) {
            if (side == 6) side = 5;
            else if (side == 7) side = 1;
          }
          if (step == 4) shield_hit(m, fallback, m.r32(ship + 0x548), ship + 0x12c, std::int32_t(side));
          stretch_to(m.r32(m.r32(ship + 0x548) + 0x70c) + 4);
          // 6d830's frame: below 0x44 of locals, 3 arguments, the return address and 4 registers.
          shield_damage(m, fallback, m.r32(m.r32(ship + 0x548) + 0x564), std::int32_t(side), amount, frame - 0x44 - 0x20);
        }
      }
      if (std::int32_t(m.r32(ship + 0x15)) >> 24 == 6) {
        for (const std::int32_t s : {0, 3, 5})
          shield_damage(m, fallback, m.r32(m.r32(ship + 0x548) + 0x564), s, 0x2ee, frame - 0x44 - 0x20);
      }
      if (m.r32(m.g(0x167744)) == 7) {
        NativePipeline pipeline(m, fallback);
        render_object(m, pipeline, m.r32(beam));
      }
    }
    m.w32(beam + 0x34, std::uint32_t(clock()));
  }
}

bool can_fire(Mem& m, std::uint32_t ship, std::uint32_t index) {
  if (std::int32_t(m.r32(ship + 0x15)) >> 24 == 2) return m.r32(m.r32(m.r32(m.g(0x1896a4)) + 0x94) + index * 0x40 + 0x3c) == 0;
  if (m.r32(ship + 0x548) == 0) return false;
  const std::uint32_t side = hit_side(m, ship, m.r32(ship + 0x548) + 0x12c);
  const std::uint32_t beam = (side < 2 || (side > 3 && side < 6)) ? 0 : 1;
  return index == beam;
}

std::int32_t phaser_accuracy(Mem& m, std::uint32_t ship) {
  const std::uint32_t target = m.r32(ship + 0x548);
  float a[3], b[3];
  m.rfv(ship + 0x12c, a, 3);
  m.rfv(target + 0x12c, b, 3);
  const float range = distance(a, b);
  const float size = m.rf(target + 0x2c);
  const float moving = float(double(m.rf(target + 0x194)) / m.rd(m.g(0xfbf6c)));
  const float by_size = float(double(size) / m.rd(m.g(0xfbf74)) * m.rd(m.g(0xfbf7c)) + m.rd(m.g(0xfbf84)));
  const double c8c = m.rd(m.g(0xfbf8c));
  const float by_range = float((c8c - double(range)) / c8c * m.rd(m.g(0xfbf94)) + m.rd(m.g(0xfbf9c)));
  const float speed = (0.0f >= moving) ? -moving : moving;  // NaN: as it is
  const double p = 1.0 - double(by_size) * double(by_range);
  const float t = (0.0 >= p) ? float(-p) : float(p);
  const double q = 1.0 - double(speed) * double(t);
  const float r = (0.0 >= q) ? float(-q) : float(q);
  return chop(double(r) * m.rd(m.g(0xfbfa4)));
}

void fire_phasers(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t esp) {
  auto clock = [&] { return m.r32(m.g(0x159554)); };
  auto kind = [&](std::uint32_t o) { return std::int32_t(m.r32(o + 0x15)) >> 24; };
  const std::uint32_t frame = esp - 0x10;
  std::uint32_t panel = 0;  // -0x28
  bool missed = false;
  if (ship == 0 || m.r32(ship + 0x548) == 0 || m.r32(m.r32(ship + 0x548) + 0x24) != 0) return;
  if (heavy_impact(m, m.r32(ship + 0x548)) || m.r32(ship + 0x110) == 0x4000) return;
  if (!(m.r8(ship + 0x29) & 2) || m.r32(ship + 0x594) != 0) return;
  bool players = false;
  if (kind(ship) == 2) {
    players = true;
    if (kind(m.r32(ship + 0x548)) == 6) {
      const std::uint32_t me = m.r32(m.r32(m.g(0x211380)) + 0xc);
      if (m.r32(me + 0x7c4) == 0) {
        const std::uint32_t r = random_below(m, 0x369) + 0x5af;
        m.w32(m.r32(m.r32(m.g(0x211380)) + 0xc) + 0x7c4, clock() + r);
      }
      fire_phasers(m, fallback, m.r32(m.r32(m.r32(m.g(0x211380)) + 0xc) + 0x548), frame - 0x5c - 8);  // locals, argument, return
    }
  } else {
    if (kind(ship) == 6) log_message(m, fallback, m.r32(ship + 0x1c), m.g(0xfbcf6));  // "Engaging auto-defenses."
    if (m.r8(m.r32(m.g(0x1896a4)) + 0x75) != 0 && (m.r32(m.g(0x210d5c)) != 4 || m.r8(m.g(0x210d60)) == 0)) {
      m.w8(m.g(0x210d60), 1);
      weapons_lock(m, fallback, m.r8(m.g(0x210d60)) != 0, frame - 0x5c - 8);  // 0x794f3
      weapon_buttons_full(m);  // 0x79164
      panel = m.r32(m.r32(m.r32(m.g(0x1896a4)) + 0x28) + 0xe3c);
      m.w32(panel + 4, 100);
      panel = m.r32(m.r32(m.r32(m.g(0x1896a4)) + 0x28) + 0xe90);
      m.w32(panel + 4, 100);
      if (m.r32(m.g(0x210d5c)) != 4) fallback.call(0x7a2cc, {4});
    }
  }
  const std::int32_t accuracy = phaser_accuracy(m, ship);
  const float size = m.rf(m.r32(ship + 0x548) + 0x2c);
  if (m.r32(m.g(0x210dc0)) == 0) alert_on(m, fallback);
  float a[3], b[3];
  m.rfv(ship + 0x12c, a, 3);
  m.rfv(m.r32(ship + 0x548) + 0x12c, b, 3);
  const float d = distance(a, b);
  if (double(d) > double(m.rf(m.g(0xfbd0e)))) {
    if (players) sound_by_id(m, fallback, std::int32_t(0x28), std::uint8_t(0));
    if (kind(ship) != 6) return;
  }
  for (std::uint32_t i = 0; i < m.r32(ship + 0x590); ++i) {
    if (players) panel = m.r32(m.r32(m.g(0x1896a4)) + 0x88) + i * 0x30;
    const std::uint32_t beam = ship + 0x59c + i * 0x3c;
    if (m.r32(beam + 0x38) != 0) continue;
    m.w32(beam + 0x34, clock());
    if (m.r32(beam + 4) != 0) {
      if (ri(m, m.r32(beam + 4)) > 0 && ri(m, m.r32(beam + 4) + 4) > 0 && can_fire(m, ship, i)) m.w32(beam + 0x38, 1);
    } else {
      if (can_fire(m, ship, i) && m.r32(beam + 0xc) != 0 && ri(m, m.r32(beam + 0xc) + 0x30) > 0x19) m.w32(beam + 0x38, 1);
    }
    if (m.r32(beam + 0x38) == 0) continue;
    if (players) {
      m.w32(beam + 0x2c, m.r32(panel + 4));
    } else {
      const std::uint32_t at = clock() + 0x369;
      m.w32(beam + 0x30, at + random_below(m, m.r32(m.g(0x18955c)) * 0x246));
    }
    m.w32(beam + 8, new_anim_texture(m, fallback, m.r32(ship + 0x598), m.g(0xfbd12)));
    if (m.r32(beam + 8) != 0) attach_anim_texture(m, m.r32(beam), m.r32(beam + 8), m.g(0xfbd1a));  // "PHASER1.LBM"
    m.w32(ship + 0x594, m.r32(ship + 0x594) + 1);
    if (std::int32_t(random_below(m, 100)) < accuracy) {
      m.w8(beam + 0x1c, 0);
      continue;
    }
    missed = true;
    m.w8(beam + 0x1c, 1);
    std::uint32_t yaw = 0x564 - random_below(m, 0xa80);
    std::uint32_t pitch = 0x2b2 - random_below(m, 0x564);
    yaw &= 0x3fff;
    pitch &= 0x3fff;
    float wobble[3];
    vector_along(wobble, float(double(size) * m.rd(m.g(0xfbd26))), std::int32_t(yaw), std::int32_t(pitch));
    m.wf(beam + 0x20, wobble[0]);
    m.wf(beam + 0x24, wobble[1]);
    m.wf(beam + 0x28, wobble[2]);
    const std::uint32_t y = m.r32(beam + 0x24);
    m.wf(beam + 0x24, -m.rf(beam + 0x28));
    m.w32(beam + 0x28, y);
    m.w32(beam + 0x30, clock() + 0x123);
  }
  if (missed && players) sound_later(m, fallback, std::int32_t(0x1c), std::int32_t(0x91), std::uint8_t(0));
  if (m.r32(ship + 0x594) == 0) return;
  if (!(m.r8(ship + 0x28) & 4)) {
    const std::uint32_t k = players ? 2 : 3;
    ship_event(m, fallback, ship, k, frame - 0x5c - 0xc);
    ship_event(m, fallback, m.r32(ship + 0x548), k, frame - 0x5c - 0xc);
    m.w8(ship + 0x28, m.r8(ship + 0x28) | 4);
  }
  m.w32(m.r32(ship + 0x564) + 0xc0, 1);
  m.w32(m.r32(m.r32(ship + 0x548) + 0x564) + 0xc0, 2);
  if (m.r8(ship + 0x2b) & 8) m.w8(ship + 0x2b, m.r8(ship + 0x2b) & 0xf7);
  const std::uint32_t target = m.r32(ship + 0x548);
  if (!(m.r8(target + 0x28) & 1)) {
    m.w8(m.r32(ship + 0x548) + 0x28, m.r8(m.r32(ship + 0x548) + 0x28) | 2);
    m.w8(m.r32(ship + 0x548) + 0x28, m.r8(m.r32(ship + 0x548) + 0x28) | 1);
  } else {
    m.w8(m.r32(ship + 0x548) + 0x28, m.r8(m.r32(ship + 0x548) + 0x28) & 0xfd);
  }
  sound_by_id(m, fallback, std::int32_t(players ? 0x1eu : 0x1au), std::uint8_t(0));
  if (m.r32(ship + 0x120) != 0) {
    const double loud = double(ri(m, m.g(0x102ac4)));
    float volume = float(loud);
    // The camera's position in game axes (b968c), in the original's frame at -0x58.
    const std::uint32_t at = frame - 0x58;
    m.w32(at, m.r32(m.g(0x211f2c)));
    m.w32(at + 4, m.r32(m.g(0x211f34)));
    m.wf(at + 8, -m.rf(m.g(0x211f30)));
    float cam[3], here[3];
    m.rfv(at, cam, 3);
    m.rfv(ship + 0x12c, here, 3);
    const float far = distance(here, cam);
    if (!(double(far) <= m.rd(m.g(0xfbd2e)) || std::isnan(far))) {
      volume = 0.0f;
    } else {
      const double c = m.rd(m.g(0xfbd36));
      volume = float((c - double(far)) / c * loud);
    }
    play_sound(m, fallback, m.r32(ship + 0x120), std::int32_t(1), 8, std::uint8_t(0), std::uint32_t(chop(double(volume))));
  }
  push_camera_request(m, fallback, ship, 0, std::int32_t(m.r32(ship + 0xc8) | 0x4000));
}

void launcher_offset(Mem& m, std::uint32_t ship, float* out, std::uint32_t index) {
  float turn[12], mount[3];
  rotation_matrix(ri(m, ship + 0x150), ri(m, ship + 0x154), ri(m, ship + 0x158), turn);
  m.rfv(ship + 0x56c + index * 0xc, mount, 3);
  transform(out, mount, turn);
}

std::uint32_t torpedo_tube(Mem& m, std::uint32_t ship, std::uint32_t target) {
  const std::uint32_t side = hit_side(m, ship, target + 0x12c);
  return (side < 2 || (side > 3 && side < 6)) ? 6 : 7;
}

void fire_torpedoes(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint8_t homing, std::int32_t spread, std::uint32_t esp) {
  auto clock = [&] { return m.r32(m.g(0x159554)); };
  auto kind = [&](std::uint32_t o) { return std::int32_t(m.r32(o + 0x15)) >> 24; };
  const std::uint32_t frame = esp - 0x10;
  std::int32_t count = 0, fan = 0, step = 0;
  bool players = false;
  if (ship == 0 || m.r32(ship + 0x548) == 0 || m.r32(ship + 0x564) == 0) return;
  if (!(m.r8(ship + 0x29) & 4)) return;
  if (kind(ship) == 9 && ri(m, ship + 0x7e4) != 6) {
    m.w8(ship + 0x2b, m.r8(ship + 0x2b) | 0x10);
    return;
  }
  if (m.r32(m.r32(ship + 0x548) + 0x24) != 0 || m.r32(ship + 0x110) == 0x4000) return;
  const std::uint32_t record = m.r32(ship + 0x564);
  if (m.r32(m.g(0x210dc0)) == 0) alert_on(m, fallback);
  if (kind(ship) == 2) {
    players = true;
    if (kind(m.r32(ship + 0x548)) == 6) {
      const std::uint32_t me = m.r32(m.r32(m.g(0x211380)) + 0xc);
      if (m.r32(me + 0x7c4) == 0) {
        const std::uint32_t r = random_below(m, 0x369) + 0x5af;
        m.w32(m.r32(m.r32(m.g(0x211380)) + 0xc) + 0x7c4, clock() + r);
      }
      fire_phasers(m, fallback, m.r32(m.r32(m.r32(m.g(0x211380)) + 0xc) + 0x548), frame - 0x8c - 8);
    }
  }
  const std::uint32_t tube = torpedo_tube(m, ship, m.r32(ship + 0x548));
  if (kind(ship) == 2) {
    const std::uint32_t t = m.r32(m.r32(m.g(0x1896a4)) + 0x88) + tube * 0x30;
    count = ri(m, t) < ri(m, t + 4) ? ri(m, t) : ri(m, t + 4);
    m.w32(t, std::uint32_t(ri(m, t) - count));
    m.w32(m.r32(t + 0x2c) + 0x30, std::uint32_t(ri(m, m.r32(t + 0x2c) + 0x30) - count));
  } else {
    count = std::int32_t(random_below(m, m.r32(m.g(0x18955c)) * 2)) + 2;
    if (count >= ri(m, record + 0xa0)) count = ri(m, record + 0xa0);
    if (m.r32(m.r32(record + 0x20) + (tube == 7 ? 0x6e4 : 0x648)) == 0) return;
    if (count != 0) {
      m.w32(record + 0xa0, std::uint32_t(ri(m, record + 0xa0) - count));
      sound_by_id(m, fallback, std::int32_t(0x1a), std::uint8_t(0));
    }
  }
  if (count <= 0) {
    const std::uint32_t t = m.r32(m.r32(m.g(0x1896a4)) + 0x88);
    if (kind(ship) == 2 && m.r32(t + 0x120) == 0 && m.r32(m.r32(m.r32(m.g(0x1896a4)) + 0x88) + 0x150) == 0 &&
        m.r8(m.r32(m.g(0x1896a4)) + 0x75) == 0)
      sound_by_id(m, fallback, std::int32_t(0x20), std::uint8_t(0));
    return;
  }
  float a[3], b[3];
  m.rfv(ship + 0x12c, a, 3);
  m.rfv(m.r32(ship + 0x548) + 0x12c, b, 3);
  if (!(double(distance(a, b)) >= double(m.rf(m.g(0xfbc73))))) {
    if (kind(ship) == 2 && m.r8(m.r32(m.g(0x1896a4)) + 0x75) == 0) sound_by_id(m, fallback, std::int32_t(0x27), std::uint8_t(0));
    return;
  }
  if (count > 1) {
    const std::int32_t setting = ri(m, m.g(0x210e94));
    if (kind(ship) == 2 && setting > 0) {
      fan = -(setting >> 1);
      step = setting / (count - 1);
    } else if (spread > 0) {
      fan = -(spread >> 1);
      step = spread / (count - 1);
    }
  }
  if (heavy_impact(m, m.r32(ship + 0x548))) {
    fallback.call(0x27eac, {m.g(0xfbc77)});
    homing = 0;
  }
  // Speed by the ship's: |speed| + a, unless that is no more than b (then 525).
  auto launch_speed = [&](std::uint32_t add, std::uint32_t limit) {
    const float s = m.rf(ship + 0x194);
    const float size = (0.0f >= s) ? -s : s;
    const double sum = double(size) + double(m.rf(m.g(add)));
    const float v = (sum <= double(m.rf(m.g(limit))) || std::isnan(sum)) ? 525.0f : float(sum);
    return chop(double(v));
  };
  for (std::uint32_t i = 0; i < std::uint32_t(count) && ri(m, m.g(0x210e90)) <= 0x62; ++i) {
    m.w32(m.g(0x210e90), m.r32(m.g(0x210e90)) + 1);
    std::uint32_t k = 0;
    while (k < 100 && m.r8(k * 0x58 + m.r32(m.g(0x210e98)) + 1) != 0) ++k;
    const std::uint32_t t = m.r32(m.g(0x210e98)) + k * 0x58;
    m.w8(t, homing);
    m.w8(t + 1, 1);
    m.w32(t + 0x4c, ship);
    if (tube == 7) {
      if (!(0.0f >= m.rf(ship + 0x194))) {
        fallback.call(0x27eac, {m.g(0xfbc9a)});
        m.w32(t + 8, std::uint32_t(launch_speed(0xfbca0, 0xfbca4)));
      } else {
        fallback.call(0x27eac, {m.g(0xfbca8)});
        m.w32(t + 8, std::uint32_t(launch_speed(0xfbcae, 0xfbcae)));
      }
    } else if (!(0.0f <= m.rf(ship + 0x194) || std::isnan(m.rf(ship + 0x194)))) {
      fallback.call(0x27eac, {m.g(0xfbcb2)});
      m.w32(t + 8, std::uint32_t(launch_speed(0xfbcb9, 0xfbcbd)));
    } else {
      fallback.call(0x27eac, {m.g(0xfbcc1)});
      m.w32(t + 8, std::uint32_t(launch_speed(0xfbcc8, 0xfbcc8)));
    }
    m.rfv(ship + 0x12c, a, 3);
    m.rfv(m.r32(ship + 0x548) + 0x12c, b, 3);
    m.w32(t + 0x14, std::uint32_t(chop(double(distance(a, b)) * m.rd(m.g(0xfbccc)))));
    float off[3];
    launcher_offset(m, ship, off, 0);
    m.wf(t + 0x24, off[0]);
    m.wf(t + 0x28, off[1]);
    m.wf(t + 0x2c, off[2]);
    for (std::uint32_t c = 0; c < 3; ++c) {
      const std::int32_t r = std::int32_t(random_below(m, 3));
      m.wf(t + 0x24 + 4 * c, float((double(r) + double(m.rf(ship + 0x12c + 4 * c))) + double(m.rf(t + 0x24 + 4 * c))));
    }
    m.w32(t + 0x3c, std::uint32_t(ri(m, ship + 0x150) + fan));
    m.w32(t + 0x40, tube == 7 ? std::uint32_t(ri(m, ship + 0x154) + 0x2000) : m.r32(ship + 0x154));
    m.w32(t + 0x44, m.r32(ship + 0x158));
    fan += step;
    m.w32(t + 0x3c, m.r32(t + 0x3c) & 0x3fff);
    m.w32(t + 0x40, m.r32(t + 0x40) & 0x3fff);
    m.w32(t + 0x44, m.r32(t + 0x44) & 0x3fff);
    m.w32(t + 0x48, m.r32(ship + 0x560));
    m.w32(t + 0x10, m.r32(m.r32(m.r32(t + 0x48)) + 0xc));
    std::uint32_t frame_at = 0;
    if (std::int32_t(random_below(m, m.r32(t + 0x10) - 1)) > 0) frame_at = random_below(m, m.r32(t + 0x10) - 1);
    m.w32(t + 0xc, frame_at);
    m.w8(t, players ? m.r8(m.g(0x210d60)) : 1);
    m.w32(t + 0x50, m.r32(ship + 0x548));
    m.w32(t + 0x54, m.r32(ship + 0x558));
    m.w32(t + 0x20, clock() + 0x2d81);
    m.w32(t + 0x1c, m.r8(t) != 0 ? clock() + 0x246 : clock() + 0x640);
    const std::uint32_t gap = random_below(m, 0x1e) + 0x28;
    m.w32(t + 0x18, i * gap + clock());
  }
  if (!(m.r8(ship + 0x28) & 4)) {
    const std::uint32_t k = players ? 2 : 3;
    ship_event(m, fallback, ship, k, frame - 0x8c - 0xc);
    ship_event(m, fallback, m.r32(ship + 0x548), k, frame - 0x8c - 0xc);
    m.w8(ship + 0x28, m.r8(ship + 0x28) | 4);
  }
  m.w32(m.r32(ship + 0x564) + 0xc0, 1);
  m.w32(m.r32(m.r32(ship + 0x548) + 0x564) + 0xc0, 2);
  if (m.r8(ship + 0x2b) & 8) m.w8(ship + 0x2b, m.r8(ship + 0x2b) & 0xf7);
  if (!(m.r8(m.r32(ship + 0x548) + 0x28) & 1)) {
    m.w8(m.r32(ship + 0x548) + 0x28, m.r8(m.r32(ship + 0x548) + 0x28) | 2);
    m.w8(m.r32(ship + 0x548) + 0x28, m.r8(m.r32(ship + 0x548) + 0x28) | 1);
  } else {
    m.w8(m.r32(ship + 0x548) + 0x28, m.r8(m.r32(ship + 0x548) + 0x28) & 0xfd);
  }
  push_camera_request(m, fallback, ship, 0, std::int32_t(m.r32(ship + 0xc8) | 0x4000));
  if (kind(ship) == 2) sound_later(m, fallback, std::int32_t(0x22), std::int32_t(0x91), std::uint8_t(0));
  if (m.r32(ship + 0x124) != 0) {
    const double loud = double(ri(m, m.g(0x102ac4)));
    float volume;
    const std::uint32_t at = frame - 0x88;  // b968c: the camera's position in game axes
    m.w32(at, m.r32(m.g(0x211f2c)));
    m.w32(at + 4, m.r32(m.g(0x211f34)));
    m.wf(at + 8, -m.rf(m.g(0x211f30)));
    float cam[3], here[3];
    m.rfv(at, cam, 3);
    m.rfv(ship + 0x12c, here, 3);
    const float far = distance(here, cam);
    if (!(double(far) <= m.rd(m.g(0xfbcd4)) || std::isnan(far))) {
      volume = 0.0f;
    } else {
      const double c = m.rd(m.g(0xfbcdc));
      volume = float((c - double(far)) / c * loud);
    }
    play_sound(m, fallback, m.r32(ship + 0x124), std::int32_t(1), 8, std::uint8_t(0), std::uint32_t(chop(double(volume))));
  }
}

void weapons_lock(Mem& m, Fallback& fallback, bool on, std::uint32_t esp) {
  const std::uint32_t button = m.r32(m.r32(m.r32(m.g(0x1896a4)) + 0x48) + 0xaa0);
  auto redraw = [&] {
    if (m.r32(m.g(0x210e18)) == 3 && m.r32(m.g(0x167744)) == 7) draw_button_picture(m, button);
  };
  if (!on) {
    m.w8(button + 1, 0);
    redraw();
    return;
  }
  m.w8(button + 1, 1);
  redraw();
  const std::uint32_t ships = m.r32(m.g(0x211380));
  const std::uint32_t eng = m.r32(m.r32(ships + 0xc) + 0x564);
  const std::uint32_t flags = m.r32(m.r32(ships + 0xc) + 0x28);
  if ((flags & 0x800000) || (flags & 0x1000000) || m.r32(ships) <= 1) {
    sound_by_id(m, fallback, std::int32_t(0x6b), std::uint8_t(0));
    m.w8(m.g(0x210d60), 0);
    m.w8(button + 1, 0);
    redraw();
    return;
  }
  for (std::int32_t i = 0; i < std::int32_t(m.r32(eng + 0x24)); ++i) {
    const std::uint32_t s = m.r32(eng + 0x20) + std::uint32_t(i) * 0x9c;
    if ((m.r32(s + 0x20) == 1 || m.r32(s + 0x20) == 2) && m.r32(s + 0x60) == 0) {
      m.w32(s + 0x34, m.r32(s + 0x38));
      m.w32(s + 0x98, m.r32(s + 0x38));
      m.w32(s + 0x90, m.r32(s + 0x38));
    }
  }
  sound_after(m, fallback, std::int32_t(0x1b), std::uint8_t(0));
  const std::uint32_t enemy = m.r32(ships + 4);
  if (enemy != 0 && m.r32(enemy + 0xd0) != 0) ship_event(m, fallback, enemy, 0, esp - 0x10 - 0x1c - 8 - 4);  // 0x770b2
}

}  // namespace afu::space
