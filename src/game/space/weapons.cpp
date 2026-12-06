// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/weapons.h"

#include <climits>
#include <cmath>
#include <cstring>

#include "afu/space/damage.h"
#include "afu/space/flight.h"
#include "afu/space/fx.h"
#include "afu/space/math3d.h"
#include "afu/space/render3d.h"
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
      if (ri(m, m.r32(t + 0x4c) + 0x1c) == 2) fallback.call(0x75090, {0x26, 0});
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
        if (std::int32_t(m.r32(m.r32(t + 0x4c) + 0x15)) >> 24 == 2) fallback.call(0x75090, {0x21, 0});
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
      if (ri(m, m.r32(t + 0x4c) + 0x1c) == 2) fallback.call(0x75090, {0x1f, 0});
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
        if (std::int32_t(m.r32(m.r32(t + 0x4c) + 0x15)) >> 24 == 2) fallback.call(0x75090, {0x25, 0});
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
    fallback.call(0x8941b, {m.r32(beam + 8)});
    m.w32(beam + 8, 0);
    m.w32(ship + 0x594, m.r32(ship + 0x594) - 1);
  };
  const std::uint32_t target = m.r32(ship + 0x548);
  if (target == 0 || heavy_impact(m, target) || m.r32(ship + 0x110) == 0x4000) {
    for (std::uint32_t i = 0; i < m.r32(ship + 0x590); ++i) {
      const std::uint32_t beam = ship + 0x59c + i * 0x3c;
      if (m.r32(beam + 0x38) == 0) continue;
      if (m.r32(beam + 8) != 0) fallback.call(0x8941b, {m.r32(beam + 8)});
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

}  // namespace afu::space
