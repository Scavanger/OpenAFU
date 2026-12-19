// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/flight.h"
#include "afu/space/viewport.h"
#include "afu/space/sound.h"
#include "afu/space/tactics.h"
#include "afu/space/gfx.h"
#include "afu/space/levels.h"
#include "afu/space/ui.h"
#include "afu/space/small.h"

#include <cmath>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

#include "afu/space/ai.h"
#include "afu/space/camera.h"
#include "afu/space/engineering.h"
#include "afu/space/damage.h"
#include "afu/space/fx.h"
#include "afu/space/weapons.h"
#include "afu/space/math3d.h"
#include "afu/space/pipeline.h"
#include "afu/space/render3d.h"
#include "afu/space/scanner.h"
#include "afu/space/sensors.h"
#include "afu/space/stars.h"

namespace afu::space {

void engine_speed(Mem& m, std::uint32_t ship) {
  const std::uint32_t eng = m.r32(ship + 0x564);
  const std::uint32_t sys = m.r32(eng + 0x20);
  auto ratio = [&](std::uint32_t a, std::uint32_t b) {
    return double(std::int32_t(m.r32(sys + a))) / double(std::int32_t(m.r32(sys + b)));
  };
  auto dc = [&](std::uint32_t original) { return m.rd(m.g(original)); };
  const double p1 = double(std::int32_t(m.r32(eng + 0x6c))), p2 = double(std::int32_t(m.r32(eng + 0x88)));
  float s;
  if ((std::int32_t(m.r32(ship + 0x15)) >> 24) == 2) {
    const float f3 = float(ratio(0x11dc, 0x11e4) * dc(0xfc3e8));
    const float f4 = float(ratio(0x1278, 0x1280) * dc(0xfc3f0));
    const float f5 = float(ratio(0x1314, 0x131c) * dc(0xfc3f0));
    float g = float(ratio(0x144c, 0x1454) * dc(0xfc3f0));
    g = float(double(g) + double(m.rf(m.g(0xfc3f8))));
    g = float(p1 / dc(0xfc3fc) * double(g));
    float h = float(ratio(0x14e8, 0x14f0) * dc(0xfc404));
    h = float(p2 / dc(0xfc3fc) * double(h));
    const double total = (double(f3) + double(f4)) + double(f5);
    s = float((total * dc(0xfc40c)) * (double(g) + double(h)));
    if (1.0 <= double(s) || s != s) s = 1.0f;
    std::uint32_t bits;
    std::memcpy(&bits, &s, 4);
    if ((bits & 0x7fffffff) == 0 && !(0.0 >= total)) s = 0.15f;  // (jb: unordered too)
  } else {
    const float f3 = float(ratio(0x9f0, 0x9f8) * dc(0xfc414));
    const float f4 = float(ratio(0x954, 0x95c) * dc(0xfc41c));
    float g = float(ratio(0xb28, 0xb30) * dc(0xfc424));
    g = float(p1 / dc(0xfc42c) * double(g));
    float h = float(ratio(0xbc4, 0xbcc) * dc(0xfc434));
    h = float(p2 / dc(0xfc42c) * double(h));
    const double total = double(f3) + double(f4);
    s = float((total * dc(0xfc43c)) * (double(g) + double(h)));
    if (1.0 <= double(s) || s != s) s = 1.0f;
    std::uint32_t bits;
    std::memcpy(&bits, &s, 4);
    if ((bits & 0x7fffffff) == 0 && !(0.0 >= total)) s = 0.15f;  // (jb: unordered too)
  }
  m.wf(ship + 0x1a8, m.rf(ship + 0x1ac) * s);
}

bool push_speed_sample(Mem& m, std::uint32_t a, float limit, float push) {
  const float sum = float((((double(m.rf(a)) + double(m.rf(a + 4))) + double(m.rf(a + 8))) + double(push)) + double(push));
  m.w32(a + 8, m.r32(a + 4));  // memmove(a + 4, a, 8)
  m.w32(a + 4, m.r32(a));
  const float n = float(double(sum) / 5.0);  // 0xfc3cc
  const double d = double(n) - double(m.rf(a));
  const float ad = (0.0 >= d) ? float(-d) : float(d);
  const bool over = double(ad) > 20.0;  // 0xfc3d4 (float)
  float r;
  if (0.0 > double(push)) r = (-limit > n) ? -limit : n;
  else r = (limit >= n) ? n : limit;
  m.wf(a, r);
  return over;
}

void engine_load(Mem& m, std::uint32_t ship) {
  const float f = m.rf(ship + 0x194) / m.rf(ship + 0x1ac);
  const std::uint32_t sys = m.r32(m.r32(ship + 0x564) + 0x20);
  auto set = [&](std::uint32_t from, std::uint32_t to, double c) {
    m.w32(sys + to, std::uint32_t(truncate_to_int(double(std::int32_t(m.r32(sys + from))) * c * double(f))));
  };
  if ((std::int32_t(m.r32(ship + 0x15)) >> 24) == 2) {
    const double c = m.rd(m.g(0xfc3d8));
    set(0x11e4, 0x11f8, c);
    set(0x1280, 0x1294, c);
    set(0x131c, 0x1330, c);
  } else {
    set(0x9f8, 0xa0c, m.rd(m.g(0xfc3e0)));
  }
}

void apply_turn(Mem& m, std::uint32_t o) {
  if (m.r32(o + 0x18) == 0 && m.r32(o + 0x1c) == 0 && m.r32(o + 0x20) == 0) return;
  float r1[9], r2[9], mat[9];
  rotation_matrix(std::int32_t(m.r32(o + 0x18)), std::int32_t(m.r32(o + 0x1c)), std::int32_t(m.r32(o + 0x20)), r1);
  rotation_matrix(std::int32_t(m.r32(o + 0x24)), std::int32_t(m.r32(o + 0x28)), std::int32_t(m.r32(o + 0x2c)), r2);
  multiply(mat, r1, r2);
  std::int32_t a[3];
  angles_of_turn(m, mat, m.g(0x167d8c), a);
  m.w32(o + 0x24, std::uint32_t(a[0]));
  m.w32(o + 0x28, std::uint32_t(a[1]));
  m.w32(o + 0x2c, std::uint32_t(a[2]));
}

void move_ship(Mem& m, std::uint32_t ship, bool steered) {
  const std::uint32_t P = ship + 0x12c, T = P + 0x30, V = P + 0x34;
  // Ticks since the last move, at most 0x246 (the clock is read again for the value).
  auto since = [&] { return std::int32_t(m.r32(m.g(0x159554)) - m.r32(P + 0x88)); };
  const std::int32_t dt = since() > 0x246 ? 0x246 : since();
  const float tf = float(double(dt) / m.rd(m.g(0xfc24f)));
  float x = 0.0f, y = 0.0f, z = 0.0f;
  auto sign_of = [](std::int32_t k) { return k > 0 ? 1 : (k < 0 ? -1 : 0); };
  auto abs_of = [](std::int32_t k) { return k > 0 ? k : -k; };
  auto abs_f = [](float f) { return (0.0 >= double(f)) ? -f : f; };
  if (steered) {
    const float top = m.rf(m.g(0x167d28));
    float s = m.rf(P + 0x68);
    x = m.rf(V);
    y = m.rf(V + 4);
    z = m.rf(V + 8);
    if (double(s) >= double(top)) s = top;
    const std::int32_t k = truncate_to_int(double(s) / double(top) * double(m.rf(m.g(0xfc257))));
    const std::int32_t idx = abs_of(k >> 1);
    float f = m.rf(m.g(0x167d2c) + std::uint32_t(idx) * 4);
    if (double(m.rf(ship + 0x2c)) < double(m.rf(m.g(0xfc25b)))) {
      f = float(double(f) * m.rd(m.g(0xfc25f)));
      if (!(1.0 > double(f))) f = 1.0f;
    }
    x = x * f;
    y = y * f;
    z = z * f;
  } else {
    const std::uint32_t mode = m.r32(T + 0x14);
    if (mode == 1 || mode == 2) {
      m.wf(T + 0x10, float(double(m.rf(T + 0x10)) - double(m.rf(T + 0x10)) * double(tf)));
      const float a = abs_f(m.rf(T + 0x10));
      if (!(double(a) >= m.rd(m.g(mode == 1 ? 0xfc267 : 0xfc26f)))) {
        m.w32(T + 0x10, 0);
        m.w32(T + 0x14, 0);
      }
    }
    auto rate = [&](std::uint32_t at) {
      const std::int32_t k = truncate_to_int(double(m.rf(at)) / m.rd(m.g(0xfc277)) * m.rd(m.g(0xfc27f)));
      const std::int32_t v = std::int32_t(std::uint32_t(sign_of(k)) * m.r32(m.g(0x167b3c) + std::uint32_t(abs_of(k)) * 4));
      return float(v);
    };
    y = rate(V + 4);
    x = rate(V);
    z = rate(V + 8);
    std::uint32_t tbits = m.r32(T + 0x10);
    if (tbits & 0x7fffffff) {
      const float t10 = m.rf(T + 0x10);
      const std::int32_t k = truncate_to_int(double(t10) / m.rd(m.g(0xfc287)) * m.rd(m.g(0xfc28f)));
      const float sg = float(sign_of(k));
      float w = sg * m.rf(m.g(0x167c8c) + std::uint32_t(abs_of(k)) * 4);
      const float a = abs_f(m.rf(P + 0x64));
      const float b = abs_f(w);
      if (double(b) > double(a)) w = float(double(w) - double(w) * double(tf));
      else w = float(double(w) * double(tf) + double(w));
      if (!(double(w) >= double(m.rf(m.g(0xfc297))))) w = -500.0f;
      m.wf(P + 0x64, w);
      const std::int32_t k2 = truncate_to_int(double(t10) / m.rd(m.g(0xfc29b)) * m.rd(m.g(0xfc2a3)));
      const float g = m.rf(m.g(0x167d2c) + std::uint32_t(abs_of(k2)) * 4);
      x = x * g;
      y = y * g;
      z = z * g;
    }
  }
  m.w32(P + 0x18, std::uint32_t(truncate_to_int(x)));
  m.w32(P + 0x1c, std::uint32_t(truncate_to_int(y)));
  m.w32(P + 0x20, std::uint32_t(truncate_to_int(z)));
  apply_turn(m, P);
  for (std::uint32_t o : {0x24u, 0x28u, 0x2cu}) m.w32(P + o, m.r32(P + o) & 0x3fff);
  if (push_speed_sample(m, P + 0x68, m.rf(P + 0x7c), m.rf(P + 0x64))) engine_load(m, ship);
  const float step = m.rf(P + 0x68) * tf;
  float v[3];
  vector_along(v, step, std::int32_t(m.r32(P + 0x24)), std::int32_t(m.r32(P + 0x28)));
  for (int k = 0; k < 3; ++k) m.wf(P + 4 * std::uint32_t(k), m.rf(P + 4 * std::uint32_t(k)) + v[k]);
  vector_along(v, m.rf(P + 0x68), std::int32_t(m.r32(P + 0x24)), std::int32_t(m.r32(P + 0x28)));
  for (int k = 0; k < 3; ++k) m.wf(P + 0xc + 4 * std::uint32_t(k), v[k]);
  const std::uint32_t ro = m.r32(ship + 0xc4);
  m.w32(ro, m.r32(P));                 // 0xbb658: (x, -z, y)
  m.wf(ro + 4, -m.rf(P + 8));
  m.w32(ro + 8, m.r32(P + 4));
  m.w32(ro + 0xc, m.r32(P + 0x24) & 0x3fff);  // 0xbb69c
  m.w32(ro + 0x10, m.r32(P + 0x28) & 0x3fff);
  m.w32(ro + 0x14, m.r32(P + 0x2c) & 0x3fff);
  m.w32(P + 0x88, m.live32(m.g(0x159554)));  // read again here: the timer may have ticked
  for (std::uint32_t k = 0x2d0; k-- > 0;) m.w8(ship + 0x1e0 + k, m.r8(ship + 0x1c8 + k));  // memmove
  for (std::uint32_t o = 0; o < 0x18; o += 4) m.w32(ship + 0x1c8 + o, m.r32(ship + 0x12c + o + (o >= 0xc ? 0x18 : 0)));
}

bool nearer_than(const float* a, const float* b, float limit) {
  return !(distance(a, b) >= limit);
}

bool may_collide(Mem& m, std::uint32_t a, std::uint32_t b) {
  if (m.r32(b + 0x24) != 0 || (m.r8(b + 0x28) & 0x80)) return false;
  float pa[3], pb[3];
  m.rfv(a + 0x12c, pa, 3);
  m.rfv(b + 0x12c, pb, 3);
  const float d = distance(pa, pb);
  if (double(d) > m.rd(m.g(0xfc46c))) return false;
  auto magnitude = [&](std::uint32_t ship) {
    const float v = m.rf(ship + 0x194);
    return 0.0f >= v ? -v : v;
  };
  const double slow = m.rd(m.g(0xfc474));
  if (!(double(magnitude(a)) >= slow) && !(double(magnitude(b)) >= slow)) {
    if (!(double(m.rf(b + 0x2c)) + double(m.rf(a + 0x2c)) >= double(d))) return false;
  }
  float va[3], vb[3], na[3], nb[3];
  m.rfv(a + 0x138, va, 3);
  m.rfv(b + 0x138, vb, 3);
  for (int k = 0; k < 3; ++k) {
    na[k] = pa[k] + va[k];
    nb[k] = pb[k] + vb[k];
  }
  const float lb = length(vb);
  const float la = length(va);
  const float fastest = la >= lb ? la : lb;
  float limit = float(double(fastest) * m.rd(m.g(0xfc47c)));
  const float sb = m.rf(b + 0x2c), sa = m.rf(a + 0x2c);
  const float size = sb > sa ? sb : sa;
  limit = float(double(limit) + double(size));
  if (nearer_than(pa, pb, limit)) return true;
  if (nearer_than(na, nb, limit)) return true;
  float dv[3];
  for (int k = 0; k < 3; ++k) dv[k] = va[k] - vb[k];
  return nearer_than(pa, pb, float(double(length(dv)) * m.rd(m.g(0xfc484))));
}

void smooth_steering(Mem& m, std::uint32_t state, const std::uint32_t p[4]) {
  auto sign = [](float x) { return 0.0f >= x ? (0.0f <= x ? 0 : -1) : 1; };
  auto s = [&](int k) { return state + 4 * std::uint32_t(k); };
  static const std::uint32_t kDamp[3] = {0xfc444, 0xfc44c, 0xfc454};
  for (int k = 0; k < 3; ++k)
    if (sign(m.rf(p[k])) != sign(m.rf(s(4 + k)))) m.wf(p[k], float(double(m.rf(p[k])) * m.rd(m.g(kDamp[k]))));
  float raw[4], smooth[4];
  for (int k = 0; k < 4; ++k) {
    raw[k] = float((((double(m.rf(s(4 + k))) + m.rf(s(12 + k))) + m.rf(s(20 + k))) + m.rf(s(28 + k))) + m.rf(p[k]));
    smooth[k] = float((((double(m.rf(s(k))) + m.rf(s(8 + k))) + m.rf(s(16 + k))) + m.rf(s(24 + k))) + m.rf(p[k]));
  }
  for (int a = 0x5c; a >= 0; a -= 4) m.w32(state + 0x20 + std::uint32_t(a), m.r32(state + std::uint32_t(a)));
  float r[4];
  for (int k = 0; k < 4; ++k) {
    r[k] = float((double(smooth[k]) + double(raw[k])) / m.rd(m.g(0xfc45c)));
    r[k] = float((double(r[k]) + double(m.rf(s(8 + k)))) * m.rd(m.g(0xfc464)));
  }
  for (int k = 0; k < 4; ++k) {
    m.wf(s(4 + k), m.rf(p[k]));
    m.wf(s(k), r[k]);
  }
  for (int k = 0; k < 4; ++k) m.wf(p[k], r[k]);
}

void steer_towards(Mem& m, std::uint32_t ship, std::uint32_t target, std::uint32_t out) {
  const std::uint32_t pos = ship + 0x12c;
  float a[3], b[3], c[3], d[3], mat[9];
  a[0] = m.rf(target) - m.rf(pos);
  a[1] = m.rf(pos + 8) - m.rf(target + 8);
  a[2] = m.rf(target + 4) - m.rf(pos + 4);
  b[0] = a[2];
  b[1] = 0.0f;
  b[2] = -a[0];
  inverse_rotation_matrix(std::int32_t(m.r32(pos + 0x24)), std::int32_t(m.r32(pos + 0x28)),
                          std::int32_t(m.r32(pos + 0x2c)), mat);
  transform(c, a, mat);
  transform(d, b, mat);
  a[0] = c[0];
  a[2] = c[2];
  a[1] = 0.0f;
  auto f = [&](std::uint32_t k) { return m.rf(m.g(0xfc2ab + 4 * k)); };
  // Wrap to ±0x2000 and limit; the original rereads each stored value.
  auto clamp = [&](std::uint32_t o, std::uint32_t k, float lim) {
    if (m.rf(o) > f(k)) m.wf(o, m.rf(o) + f(k + 1));
    if (m.rf(o) > f(k + 2)) m.wf(o, lim);
    else if (!(m.rf(o) >= f(k + 3))) m.wf(o, -lim);
  };
  const std::int32_t yaw = angle_of(c[0], c[2]);
  m.wf(out, float(yaw));
  clamp(out, 0, 128.0f);
  const std::int32_t pitch = angle_of(-c[1], length(a));
  m.wf(out + 4, float(pitch));
  clamp(out + 4, 4, 128.0f);
  inverse_rotation_matrix(yaw, pitch, 0, mat);
  transform(b, d, mat);
  m.wf(out + 8, float(angle_of(b[1], b[0])));
  clamp(out + 8, 8, 64.0f);
  for (std::uint32_t k = 0; k < 3; ++k) {
    const float v = m.rf(out + 4 * k);
    const float mag = 0.0f >= v ? -v : v;
    if (!(mag >= f(12 + k))) m.wf(out + 4 * k, 0.0f);
  }
}

bool heavy_impact(Mem& m, std::uint32_t ship) {
  if (m.r32(ship + 0x110) != 0x4000) return false;
  if (std::int32_t(m.r32(ship + 0x15)) >> 24 == 2) return false;
  return (m.r8(ship + 0x29) & 0x20) != 0;
}

void ship_motion(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t esp) {
  // Below `esp`: 4 registers and 0x48 of locals, then the callee's arguments, return address and
  // registers: the frame of a callee with n arguments.
  auto callee_frame = [&](std::uint32_t n) { return esp - 0x10 - 0x48 - 4 * n - 4 - 0x10; };
  const bool players = std::int32_t(m.r32(ship + 0x15)) >> 24 == 2;
  const bool computer = !players || m.r8(ship + 0x554) != 0 || m.r8(m.r32(m.g(0x1896a4)) + 0x75) != 0;
  if (computer) {
    const std::uint32_t turn = ship + 0x160;
    const std::uint32_t other = m.r32(ship + 0x548);
    auto clock = [&] { return m.r32(m.g(0x159554)); };
    if (other != 0 && may_collide(m, ship, other)) {
      fallback.call(0x27eac, {m.g(0xfc1f0)});  // MonoPrint "Collision Imminent\n" (nothing without a mono screen)
      m.w32(ship + 0x7bc, clock() + 0x5af);
      m.w32(ship + 0x7cc, clock() + 0x5af);
      m.w32(ship + 0x7b4, clock() + 0x5af);
      m.w32(ship + 0x7d0, clock() + 0x5af);
      steer_towards(m, ship, other + 0x12c, turn);
      for (std::uint32_t k = 0; k < 3; ++k)
        if ((m.r32(turn + 4 * k) & 0x7fffffff) == 0) m.w32(turn + 4 * k, 0x3f800000);
      for (std::uint32_t k = 0; k < 3; ++k) {
        const float v = m.rf(turn + 4 * k);
        const std::int32_t sign = 0.0f >= v ? (0.0f <= v ? 0 : -1) : 1;
        m.wf(turn + 4 * k, float(-sign * 100));
      }
      m.wf(ship + 0x16c, 100.0f);
      const double dt = m.rf(m.g(0x210e00));
      const float speed = m.rf(ship + 0x194);
      if (!(double(speed) >= m.rd(m.g(0xfc204)))) {
        m.wf(ship + 0x194, float(dt * m.rd(m.g(0xfc20c)) + double(m.rf(ship + 0x194))));
        m.wf(ship + 0x190, float(dt * m.rd(m.g(0xfc214)) + double(m.rf(ship + 0x190))));
      } else {
        if (double(m.rf(ship + 0x194)) > m.rd(m.g(0xfc21c))) {
          m.wf(ship + 0x194, float(double(m.rf(ship + 0x194)) - dt * m.rd(m.g(0xfc224))));
          m.wf(ship + 0x190, float(double(m.rf(ship + 0x190)) - dt * m.rd(m.g(0xfc22c))));
        }
        m.wf(ship + 0x16c, 0.0f);
      }
      const float own = m.rf(ship + 0x2c), theirs = m.rf(other + 0x2c);
      const float touch = own >= theirs ? theirs : own;
      float pa[3], pb[3];
      m.rfv(ship + 0x12c, pa, 3);
      m.rfv(other + 0x12c, pb, 3);
      const float d = distance(pa, pb);
      if (touch > d) {
        log_message(m, fallback, m.r32(ship + 0x1c), m.g(0xfc234));  // "Collision Imminent"
        for (const std::uint32_t s : {ship, other}) {
          std::uint32_t amount, system;
          if (heavy_impact(m, s)) {
            amount = random_below(m, 2000) + 2000;
          } else {
            amount = random_below(m, 200) + 200;
          }
          system = random_below(m, 5);
          shield_damage(m, fallback, m.r32(s + 0x564), std::int32_t(system), std::int32_t(amount), callee_frame(3));
        }
        if (!(double(touch) > double(d) * m.rd(m.g(0xfc247)))) {
          start_explosion(m, fallback, ship);
          start_explosion(m, fallback, other);
        } else {
          for (const std::uint32_t s : {ship, other})
            if (random_below(m, 5) == 2) destroy_ship(m, fallback, s, callee_frame(1));
            else start_explosion(m, fallback, s);
        }
      }
    } else if (m.r8(ship + 0x1c4) != 0 && std::int32_t(m.r32(ship + 0x7d0)) < std::int32_t(clock())) {
      steer_towards(m, ship, ship + 0x1b8, turn);
    }
    const std::uint32_t p[4] = {turn, turn + 4, turn + 8, ship + 0x16c};
    smooth_steering(m, ship + 0x4c8, p);
  }
  move_ship(m, ship, computer);
}

void ship_frame(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t esp) {
  // The original's stack below `esp`: 4 registers and 0x1c of locals, then one argument and
  // the return address for each call.
  const std::uint32_t callee_esp = esp - 0x34;
  auto kind = [&] { return std::int32_t(m.r32(ship + 0x15)) >> 24; };
  if (m.r32(ship + 0x24) != 0) return;
  if (kind() == 6) passage_frame(m, fallback, ship, callee_esp);  // 0x9677d
  if (m.r32(ship + 0x564) != 0) engineering_update(m, fallback, m.r32(ship + 0x564), callee_esp);
  if (m.r32(ship + 0x7a8) != 0) detonation_countdown(m, fallback, ship, callee_esp);
  if (m.r32(ship + 0x7c4) != 0 && std::int32_t(m.r32(ship + 0x7c4)) < std::int32_t(m.r32(m.g(0x159554))))
    destroy_ship(m, fallback, ship, callee_esp - 0x10);
  if ((m.r8(ship + 0x54c) & 0xa) == 0) engine_speed(m, ship);
  if (std::int32_t(m.r32(ship + 0x54c)) >= 100) m.w32(ship + 0x54c, 0);
  if (kind() == 2) {
    if (m.r8(m.r32(m.g(0x1896a4)) + 0x75) != 0 && m.r8(m.g(0x210d95)) != 0) {
      ship_tactics(m, fallback, ship, callee_esp);
    } else {
      if (m.r32(ship + 0x548) == 0) acquire_target(m, fallback, ship);
      if (m.r8(ship + 0x554) != 0 && m.r32(ship + 0x550) != 0) run_tactics(m, fallback, m.r32(ship + 0x550), esp - 0x10 - 0x1c - 8);  // 0x7d458
    }
  } else {
    if (kind() == 9 && (m.r8(ship + 0x2b) & 0x10)) cloak_step(m, ship, false);  // 0x7cb69
    ship_tactics(m, fallback, ship, callee_esp);
  }
  ship_motion(m, fallback, ship, callee_esp);
  if (m.r32(ship + 0x114) != 0) fade_effect(m, fallback, ship);
  if (m.r32(ship + 0x110) != 0x4000 && std::int32_t(m.r32(m.g(0x167744))) == 7) {
    object_effects_on(m, fallback, ship);
    NativePipeline pipeline(m, fallback);
    render_object(m, pipeline, m.r32(ship + 0xc4));
    object_effects_off(m, ship);
    auto gi = [&](std::uint32_t a) { return std::int32_t(m.r32(m.g(a))); };
    if (ship == m.r32(m.r32(m.g(0x211380)) + 4) && gi(0x167f94) != 0 && m.r8(m.g(0x167f91)) != 0) {
      if (gi(0x236a08) != 0 && gi(0x210e08) == 0) {
        std::int32_t w = gi(0x236a00) - gi(0x2369fc), h = gi(0x2369f8) - gi(0x236a04);
        if (w < 0x14 && h < 0x14) {
          const std::int32_t x = gi(0x2369fc) + ((w >> 1) + gi(0x16838c));
          const std::int32_t y = gi(0x236a04) + ((h >> 1) + gi(0x168390));
          if (gi(0x16838c) + 10 < x && gi(0x168394) - 10 > x && gi(0x168390) + 10 < y && gi(0x168398) - 10 > y) {
            const std::uint8_t colour = m.r8(ship + 0x714);
            vline(m, std::uint32_t(x - 2), std::uint32_t(y - 2), std::uint32_t(y + 2), colour);
            vline(m, std::uint32_t(x + 2), std::uint32_t(y - 2), std::uint32_t(y + 2), colour);
            hline(m, std::uint32_t(y - 2), std::uint32_t(x - 2), std::uint32_t(x + 2), colour);
            hline(m, std::uint32_t(y + 2), std::uint32_t(x - 2), std::uint32_t(x + 2), colour);
          }
        }
      } else if (gi(0x236a08) == 0) {
        target_arrow(m, fallback);  // 0x9694c
      }
    }
  } else if (m.r32(ship + 0x110) == 0x4000) {
    effect_timer(m, fallback, ship);
  }
  if (m.r8(ship + 0x708) != 0) explosion_effect(m, fallback, ship);
  if (m.r8(ship + 0x710) != 0) fallback.call(0x93831, {ship});
  if (m.r32(ship + 0x594) != 0) phaser_beams(m, fallback, ship, callee_esp);
}

void flight_keys(Mem& m, Fallback& fallback, std::uint32_t state, std::uint32_t esp) {
  auto clock = [&] { return std::int32_t(m.r32(m.g(0x159554))); };
  auto si = [&](std::uint32_t a) { return std::int32_t(m.r32(a)); };
  auto player = [&] { return m.r32(m.r32(m.g(0x211380)) + 0xc); };
  const std::uint32_t r = state + 4;  // the original's -0x1c
  const std::uint32_t callee_esp = esp - 0x10 - 0xec;
  bool pitched = false, yawed = false, rolled = false, changed = false;
  const std::uint32_t input = read_key_event(m, fallback);  // 0x28429
  std::uint32_t key = next_key(m, input);  // 0x285a7
  // tests: AFU_COMBATWARP=s sends the player's ship to warp (0x8e8c1) s seconds of game clock into the battle
  if (static const long warp_at = [] { const char* e = std::getenv("AFU_COMBATWARP"); return e ? std::atol(e) : 0L; }(); warp_at > 0) {
    static std::int64_t first = -1;
    static bool done = false;
    if (first < 0) first = clock();
    if (!done && clock() - first >= warp_at * 73) {
      done = true;
      std::fprintf(stderr, "test: warp out\n");
      fallback.call(0x8e8c1, {player()});
    }
  }
  auto step_time = [&](std::uint32_t at, std::uint32_t c) {
    return float(double(clock() - si(at)) / double(m.rf(m.g(c))));
  };
  // clamp 0.01..1 as the original does it (through doubles; NaN: 0.01 then 1).
  auto clamp_step = [&](float v, std::uint32_t low) {
    v = (double(v) <= m.rd(m.g(low)) || std::isnan(v)) ? float(0.01) : v;
    v = (1.0f <= v || std::isnan(v)) ? 1.0f : v;
    return v;
  };
  float dt;
  if (key == 0 || (key == m.r32(state + 0x1c) && m.r32(state + 0x20) != 0)) dt = step_time(state + 0x20, 0xfc2e7);
  else dt = 0.01f;
  m.w32(state + 0x20, std::uint32_t(clock()));
  dt = clamp_step(dt, 0xfc2eb);
  float dt2 = m.r32(state + 0x24) != 0 ? step_time(state + 0x24, 0xfc2f3) : 0.01f;
  float dt3 = m.r32(state + 0x28) != 0 ? step_time(state + 0x28, 0xfc2f7) : 0.01f;
  float dt4 = m.r32(state + 0x2c) != 0 ? step_time(state + 0x2c, 0xfc2fb) : 0.01f;
  dt2 = clamp_step(dt2, 0xfc2ff);
  dt3 = clamp_step(dt3, 0xfc2ff);
  dt4 = clamp_step(dt4, 0xfc2ff);
  auto nudge = [&](std::uint32_t field, float step, std::uint32_t c, bool up) {
    const double d = double(step) * m.rd(m.g(c));
    m.wf(field, float(up ? d + double(m.rf(field)) : double(m.rf(field)) - d));
  };
  // A key that acts at most once per 0x123 ticks (timer `at`); |at - clock| over 0x110d resets it.
  auto repeat = [&](std::uint32_t at, std::uint32_t stamp, auto act) {
    if (si(m.g(at)) < clock()) {
      act();
      m.w32(m.g(stamp), std::uint32_t(clock() + 0x123));
    } else {
      std::int32_t gap;
      if (si(m.g(stamp)) - clock() > 0) gap = si(m.g(stamp)) - clock();
      else gap = -(si(m.g(stamp)) - clock());
      if (gap > 0x110d) m.w32(m.g(stamp), std::uint32_t(clock()));
    }
  };
  auto camera = [&](std::uint32_t object, std::int32_t view) { request_camera(m, object, view); };
  while (key != 0) {
    const std::int32_t mapped = key_binding(m, key);  // 0x97f95
    if (mapped == -1) {
      const std::uint32_t k = key;
      if (k < 0x600) {
        if (k < 0x200) {
          if (k != 0 && k == 0x100) fallback.call(0x978e4, {});
        } else if (k <= 0x200) {
          camera(player(), 0xc);
        } else if (k < 0x400) {
          if (k == 0x300) camera(player(), 0);
        } else if (k <= 0x400) {
          if (m.r32(m.r32(m.g(0x211380)) + 4) != 0) camera(m.r32(m.r32(m.g(0x211380)) + 4), 0xc);
        } else if (k == 0x500) {
          camera(player(), 0x12);
        }
      } else if (k <= 0x600) {
        camera(player(), 5);
      } else if (k < 0x900) {
        if (k < 0x700) {
        } else if (k <= 0x700) {
          camera(player(), 7);
        } else if (k == 0x800) {
          camera(player(), 0x11);
        }
      } else if (k <= 0x900) {
        camera(player(), 9);
      } else if (k < 0xb00) {
        if (k == 0xa00) {
          turn_camera(m, truncate_to_int(double(m.rf(m.g(0x210e00))) * double(m.rf(m.g(0xfc347)))));  // 0x8fb92
          camera(player(), 0xe);
        }
      } else if (k <= 0xb00) {
        turn_camera(m, -truncate_to_int(double(m.rf(m.g(0x210e00))) * double(m.rf(m.g(0xfc34b)))));  // 0x8fb92
        camera(player(), 0xe);
      } else if (k == 0x3b00) {
        fallback.call(0x97e30, {});
      }
    } else {
      switch (mapped) {
        case 0: nudge(r + 4, dt2, 0xfc317, false); yawed = true; break;
        case 1: nudge(r + 4, dt2, 0xfc31f, true); yawed = true; break;
        case 2: nudge(r + 8, dt4, 0xfc307, false); rolled = true; break;
        case 3: nudge(r + 8, dt4, 0xfc30f, true); rolled = true; break;
        case 4: nudge(r, dt3, 0xfc32f, false); pitched = true; break;
        case 5: nudge(r, dt3, 0xfc327, true); pitched = true; break;
        case 6:
          nudge(state + 0x10, dt, 0xfc337, true);
          m.w32(state + 0x14, 0);
          changed = true;
          break;
        case 7:
          nudge(state + 0x10, dt, 0xfc33f, false);
          m.w32(state + 0x14, 0);
          changed = true;
          break;
        case 8:
          sound_by_id(m, fallback, std::int32_t(10), std::uint8_t(0));
          changed = true;
          m.w32(state + 0x14, 1);
          pitched = yawed = rolled = false;
          m.w32(r + 4, 0);
          m.w32(r, 0);
          m.w32(r + 8, 0);
          break;
        case 9:
          repeat(0x211298, 0x211298, [&] { fire_phasers(m, fallback, player(), callee_esp - 8); });
          break;
        case 10:
          repeat(0x21129c, 0x21129c, [&] { fire_torpedoes(m, fallback, player(), 0, 0, callee_esp - 0x10); });
          break;
        case 11:
          repeat(0x2112a8, 0x2112a8, [&] { toggle_view(m, fallback); });  // 0x79bf4
          break;
        case 12:
          cycle_camera(m);  // 0x8f924
          break;
        case 13:
          cycle_target(m, fallback, (m.r8(input + 4) & 3) ? -1 : 1);  // 0x951c1
          break;
        case 14:
          repeat(0x2112a0, 0x2112a0, [&] { sensor_zoom(m, false); });  // 0x8a7d2
          break;
        case 15:
          repeat(0x2112a0, 0x2112a4, [&] { sensor_zoom(m, true); });  // 0x8a5df
          break;
        default:
          break;
      }
    }
    if (m.r32(m.g(0x20fb74)) == 0) {
      m.w32(m.g(0x20fb78), 0);
      if (m.r8(m.g(0x2112b4)) != 0) {
        clear_rows(m, 10, 0x113, 0x109, 0x122, 0);
        mark_dirty_rows(m, 10, 0x113, 0x109, 0x122);
        m.w8(m.g(0x2112b4), 0);
      }
    } else {
      // The cheat prompt.
      if (m.r32(m.g(0x20fb78)) == 0) {
        m.w32(m.g(0x20fb78), std::uint32_t(clock() + 0x110d));
        m.w32(m.g(0x2112c4), std::uint32_t(clock() + 0x48));
      } else {
        std::int32_t gap;
        if (si(m.g(0x20fb78)) - clock() > 0) gap = si(m.g(0x20fb78)) - clock();
        else gap = -(si(m.g(0x20fb78)) - clock());
        if (gap > 0x110d) m.w32(m.g(0x20fb78), std::uint32_t(clock()));
      }
      gfx_save_state(m);
      gfx_set_target(m, 0);
      gfx_set_colours(m, 0xad, 0);
      clear_rows(m, 10, 0x113, 0x109, 0x122, 0);
      gfx_text(m, 10, 0x113, m.g(0xfc34f));
      m.w8(m.g(0x2112b4), 1);
      mark_dirty_rows(m, 10, 0x113, 0x109, 0x122);
      if (si(m.g(0x20fb78)) > clock() && si(m.g(0x2112c4)) < clock()) {
        const std::uint32_t k = key;
        auto mono = [&](std::uint32_t text) { fallback.call(0x27eac, {m.g(text)}); };
        if (k == 0x2000) {
          mono(0xfc37e);  // "Destroy"
          if (m.r32(m.r32(m.g(0x211380)) + 4) != 0) {
            destroy_ship(m, fallback, m.r32(m.r32(m.g(0x211380)) + 4), callee_esp - 8 - 0x10);
            camera(m.r32(m.r32(m.g(0x211380)) + 4), 0xc);
          }
          m.w32(m.g(0x20fb74), 0);
        } else if (k == 0x2100) {
          mono(0xfc386);
          if (m.r32(m.g(0x1896a8)) != 0) {
            for (std::int32_t i = 0; i < si(m.r32(m.g(0x1896a8)) + 0x24); ++i) {
              const std::uint32_t s2 = m.r32(m.r32(m.g(0x1896a8)) + 0x20) + std::uint32_t(i) * 0x9c;
              m.w32(s2 + 0x30, m.r32(s2 + 0x38));
              m.w32(s2 + 0x60, 0);
            }
          }
          m.w32(m.g(0x20fb74), 0);
        } else if (k == 0x2e00) {
          mono(0xfc38b);  // "Cloak"
          if (player() != 0) {
            m.w8(player() + 0x29, m.r8(player() + 0x29) | 0x20);
            camera(player(), 0);
            if (m.r32(player() + 0x110) == 0) start_evasion(m, fallback, player());  // 0x7c554
            else effect_ends(m, fallback, player());
          }
          m.w32(m.g(0x20fb74), 0);
        } else if (k == 0x1100) {
          mono(0xfc391);
          fallback.call(0x8e8c1, {player()});
          m.w32(m.g(0x20fb78), 0);
          m.w32(m.g(0x2112c4), 0);
        } else if (k == 0x1f00) {
          mono(0xfc396);  // "Speed"
          if (player() != 0) {
            m.w32(player() + 0x1ac, 0x44e10000);
            m.w32(player() + 0x1a8, 0x4479c000);
            m.w32(player() + 0x190, 0x4479c000);
          }
          m.w32(m.g(0x20fb74), 0);
        } else if (k == 0x1400) {
          mono(0xfc39c);  // "Torps"
          if (player() != 0) m.w32(m.r32(player() + 0x564) + 0xa0, 999);
          m.w32(m.g(0x20fb74), 0);
        } else {
          fallback.call(0x27eac, {m.g(0xfc3a2), key});  // "blood key %d\n"
        }
      }
      if (m.r32(m.g(0x20fb74)) == 0 || !(si(m.g(0x20fb78)) >= clock())) {
        m.w32(m.g(0x20fb74), 0);
        m.w32(m.g(0x20fb78), 0);
        m.w32(m.g(0x2112c4), 0);
        clear_rows(m, 10, 0x113, 0x109, 0x122, 0);
        mark_dirty_rows(m, 10, 0x113, 0x109, 0x122);
        m.w8(m.g(0x2112b4), 0);
      }
      gfx_restore_state(m);
    }
    key = next_key(m, input);  // 0x285a7
  }
  // Released axes ease back to rest.
  auto ease = [&](bool held, std::uint32_t field, std::uint32_t timer, std::uint32_t c, std::uint32_t stamp) {
    if (held) {
      m.w32(m.g(timer), 0);
      changed = true;
      m.w32(stamp, std::uint32_t(clock()));
      return;
    }
    if (m.r32(m.g(timer)) == 0) m.w32(m.g(timer), std::uint32_t(clock()));
    const float f = float(double(clock() - si(m.g(timer))) / double(m.rf(m.g(c))));
    if (1.0f > f) {
      m.wf(field, float(double(m.rf(field)) - double(m.rf(field)) * double(f)));
    } else {
      m.w32(field, 0);
      m.w32(m.g(timer), 0);
    }
    m.w32(stamp, 0);
  };
  ease(yawed, r + 4, 0x2112bc, 0xfc3b0, state + 0x24);
  ease(pitched, r, 0x2112b8, 0xfc3b4, state + 0x28);
  ease(rolled, r + 8, 0x2112c0, 0xfc3b8, state + 0x2c);
  if (changed && m.r8(player() + 0x554) != 0) {
    const std::uint32_t p = m.r32(m.r32(m.g(0x1896a4)) + 0x90);
    engage(m, fallback, 0);
    if (m.r8(m.r32(m.g(0x1896a4)) + 0x75) != 0) toggle_delegate(m, fallback, 0, callee_esp - 8);  // 0x6b9c3
    if (m.r32(m.g(0x210e18)) == 3 && m.r32(m.g(0x167744)) == 7) {
      delegate_slider(m, p);  // 0x6b8c6
    } else {
      m.w32(p + 0x60, m.r32(m.r32(m.r32(m.g(0x1896a4)) + 0xc) + 0x3c));
      m.w32(p + 0x64, m.r32(m.r32(m.r32(m.g(0x1896a4)) + 0xc) + 0x38));
    }
    if (m.r8(player() + 0x554) == 0) sound_by_id(m, fallback, std::int32_t(0xb), std::uint8_t(0));
  }
  for (const std::uint32_t field : {r + 4, r, r + 8, state + 0x10}) {
    if (double(m.rf(field)) <= m.rd(m.g(0xfc3bc)) || std::isnan(m.rf(field))) m.wf(field, -100.0f);
    if (double(m.rf(field)) >= m.rd(m.g(0xfc3c4))) m.wf(field, 100.0f);
  }
  m.w32(state + 0x1c, key);
}

std::uint8_t space_input(Mem& m, Fallback& fallback, std::uint32_t list, std::uint32_t esp) {
  const std::uint32_t mouse = m.g(0x210dc4);
  const std::uint32_t clicked = m.g(0x210dc6), released = m.g(0x210dc7), down = m.g(0x210dc5);
  std::uint8_t done = 0;
  auto clock = [&] { return std::int32_t(m.r32(m.g(0x159554))); };
  fallback.call(0x27bff, {mouse});
  std::uint32_t hit = 0;
  flight_keys(m, fallback, m.r32(m.r32(m.g(0x211380)) + 0xc) + 0x15c, esp - 0x3c);  // 0x8c86c
  const std::uint32_t buttons = m.r32(list + 4);
  for (std::uint32_t i = 0; i < m.r32(list); ++i) {
    const std::uint32_t b = buttons + i * 0x54;
    const std::int32_t mx = std::int32_t(m.r32(m.g(0x210dd0))), my = std::int32_t(m.r32(m.g(0x210dd4)));
    if (!(std::int32_t(m.r32(b + 4)) < mx && std::int32_t(m.r32(b + 8)) < my && mx < std::int32_t(m.r32(b + 0xc)) &&
          my < std::int32_t(m.r32(b + 0x10)) && m.r8(b) != 0))
      continue;
    hit = b;
    if (m.r8(b + 0x48) != 0) fallback.call(m.r32(b + 0x4c) - m.shift, {m.r32(b + 0x20)});
    if (m.r32(hit + 0x34) != 0) fallback.call(m.r32(hit + 0x34) - m.shift, {hit});
    if (m.r32(hit + 0x1c) == 1) break;
  }
  if (m.r8(clicked) != 0 || m.r8(down) != 0) {
    if (hit == 0) {
      if (m.r8(m.r32(m.g(0x1896a4)) + 0x74) != 0) {
        const std::uint32_t ship = object_under_mouse(m, mouse);  // 0x84f9c
        if (ship != 0xffffffffu) choose_target(m, fallback, ship);  // 0x95059
      }
      if (m.r8(released) != 0 || m.r8(down) != 0) {
        m.w8(clicked, 0);
        m.w8(released, 0);
        m.w32(m.g(0x210dcc), 0);
      }
    } else if (clock() > std::int32_t(m.r32(hit + 0x28))) {
      if (m.r32(hit + 0x24) != 0) {
        const std::uint32_t v = effects_volume(m);
        play_sound(m, fallback, m.r32(hit + 0x24), std::int32_t(1), 8, std::uint8_t(0), v);
      }
      if (m.r32(hit + 0x38) != 0) fallback.call(m.r32(hit + 0x38) - m.shift, {m.r32(hit + 0x20)});
      if (m.r32(hit + 0x44) != 0) refresh_group(m, fallback, hit);  // 0x2abf8
      if (m.r32(hit + 0x3c) != 0) fallback.call(m.r32(hit + 0x3c) - m.shift, {m.r32(hit + 0x20)});
      if (m.r32(hit + 0x40) != 0) fallback.call(m.r32(hit + 0x40) - m.shift, {m.r32(hit + 0x20)});
      if (m.r32(hit + 0x1c) == 5) {
        m.w32(m.g(0x210e18), button_value(m, m.r32(hit + 0x20)));
        done = 1;
      }
      if (m.r32(hit + 0x1c) == 1) m.w32(hit + 0x28, std::uint32_t(clock() + 0x48));
      if (m.r32(m.g(0x210e18)) == 4 && m.r32(hit + 0x1c) == 1) m.w32(hit + 0x28, std::uint32_t(clock() + 0x24));
      m.w8(clicked, 0);
      m.w8(released, 0);
      m.w32(m.g(0x210dcc), 0);
    } else {
      fallback.call(0x27b5e, {mouse});
    }
  }
  const std::uint32_t flags = m.g(0x210df4), leave = m.g(0x210df8), why = m.g(0x210ae8);
  for (std::uint32_t i = 0; i < m.r32(list); ++i) {
    const std::uint32_t b = m.r32(list + 4) + i * 0x54;
    if (m.r32(b + 0x1c) == 1 && button_ready(m, m.r32(b + 0x20))) {
      if (i == 0) {
        if ((m.r8(flags) & 1) && !(m.r8(flags) & 2)) fallback.call(0x6aa01, {});
        m.w32(leave, 1);
        m.w32(why, 0);
        done = 1;
      } else if (i == 1) {
        const std::uint32_t player = m.r32(m.r32(m.g(0x211380)) + 0xc);
        if (player == 0 || m.r32(player + 0x24) != 0) {
          m.w32(why, 0x1fe);
          m.w32(leave, 1);
          done = 1;
        } else if (m.r8(flags) & 2) {
          m.w32(leave, 1);
          m.w32(why, 9);
          done = 1;
        } else {
          m.w8(flags, m.r8(flags) | 8);
          std::uint32_t r;
          if (m.r8(flags) & 1) {
            fallback.call(0x14964, {0});
            fallback.call(0x1499c, {m.g(0xfb7ae), 0x61});
            mark_dirty_rows(m, 0, 0, 0x27f, 0x1df);  // 0x345ba
            r = fallback.call(0x6ad1a, {});
          } else {
            r = fallback.call(0x6abeb, {});
          }
          if (r == 0) {
            m.w32(leave, 1);
            m.w32(why, 0);
            done = 1;
          } else if ((r & 0xfe) == 0xfe) {
            m.w32(why, r);
            m.w32(leave, 1);
            done = 1;
          } else {
            fallback.call(0x14964, {0});
            fallback.call(0x1499c, {m.g(0xfb7b9), 0x61});  // "spc00a.pic"
            mark_dirty_rows(m, 0, 0, 0x27f, 0x1df);  // 0x345ba
            const std::uint32_t v = effects_volume(m);
            play_sound(m, fallback, m.g(0xfb7c4), std::int32_t(0), 8, std::uint8_t(1), v);  // "ENTERPRI.RAC"
            m.w8(m.g(0x210e04), 1);
          }
        }
      }
    }
    if (m.r32(b + 0x1c) == 7 && slider_ready(m, m.r32(b + 0x20)) && i == 0x22)
      toggle_delegate(m, fallback, m.r32(m.r32(m.g(0x1896a4)) + 0x90), esp - 0x10 - 0x24 - 8);  // 0x6b9c3
  }
  return done;
}

std::int32_t key_binding(Mem& m, std::uint32_t key) {
  const std::uint32_t i = m.g(0x2113e0);
  for (m.w32(i, 0); m.r32(i) <= 0xf; m.w32(i, m.r32(i) + 1))
    if (m.r32(m.g(0x211404) + 4 * m.r32(i)) == key) return std::int32_t(m.r32(i));
  return -1;
}

void start_evasion(Mem& m, Fallback& fallback, std::uint32_t ship) {
  if (m.r32(ship + 0x110) == 0x4000 || !(m.r8(ship + 0x29) & 0x20)) return;
  m.w32(ship + 0x114, 0x444);
  sound_by_id(m, fallback, std::int32_t(0x3e), std::uint8_t(0));
}

}  // namespace afu::space
