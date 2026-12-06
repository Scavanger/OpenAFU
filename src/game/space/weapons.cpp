// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/weapons.h"

#include <cstring>

#include "afu/space/flight.h"
#include "afu/space/fx.h"
#include "afu/space/math3d.h"
#include "afu/space/render3d.h"

namespace afu::space {

namespace {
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

void torpedoes(Mem& m, Fallback& fallback) {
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
        if (ri(m, m.r32(t + 0x50) + 0x1c) != 2) {
          if (where == 6) where = 5;
          else if (where == 7) where = 1;
        }
        if (m.r8(m.r32(t + 0x50) + 0x710) == 0) shield_hit(m, fallback, m.r32(t + 0x50), t + 0x24, std::int32_t(where));
        fallback.call(0x6def7, {m.r32(m.r32(t + 0x50) + 0x564), where, 1});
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

}  // namespace afu::space
