// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/flight.h"

#include <cstring>
#include <initializer_list>

#include "afu/space/math3d.h"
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
  const std::int32_t clk = std::int32_t(m.r32(m.g(0x159554)));
  std::int32_t dt = std::int32_t(std::uint32_t(clk) - m.r32(P + 0x88));
  if (dt > 0x246) dt = 0x246;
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

}  // namespace afu::space
