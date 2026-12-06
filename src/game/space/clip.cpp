// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/clip.h"

#include <utility>

#include "afu/space/math3d.h"

namespace afu::space {

namespace {

constexpr std::uint32_t kMask = 0x2620e4;  // the clip codes every corner still shares

void copy(Mem& m, std::uint32_t to, std::uint32_t from, int dwords) {
  for (int k = 0; k < dwords; ++k) m.w32(to + 4 * std::uint32_t(k), m.r32(from + 4 * std::uint32_t(k)));
}
std::int32_t i32(Mem& m, std::uint32_t a) { return std::int32_t(m.r32(a)); }

// The attributes a style carries, interpolated from p to q (screen corner records) into out.
void attributes(Mem& m, std::uint32_t kind, std::uint32_t out, std::uint32_t p, std::uint32_t q, double t) {
  static const std::uint8_t kOffsets[11][5] = {
      {0xc, 0x14, 0x18, 0x10, 0}, {0xc, 0x14, 0x18, 0x10, 0}, {0xc, 0x10, 0}, {0x10, 0},
      {0x14, 0x18, 0x10, 0},      {0x14, 0x18, 0x10, 0},      {0x10, 0},       {0xc, 0x14, 0x18, 0},
      {0xc, 0x14, 0x18, 0},       {0x14, 0x18, 0},            {0x14, 0x18, 0}};
  const std::uint32_t index = kind - 1;
  if (index > 10) return;
  for (const std::uint8_t* o = kOffsets[index]; *o; ++o) {
    const std::int32_t d = std::int32_t(std::uint32_t(i32(m, q + *o)) - std::uint32_t(i32(m, p + *o)));
    m.w32(out + *o, std::uint32_t(truncate_to_int(double(d) * t + double(i32(m, p + *o)))));
  }
}

// 0xc8a80 / c8bc0 / c8ce4 / c8df0 / c8edc: a new view corner checked against the planes not yet
// clipped (from `stage`: 0 left, 1 right, 2 top, 3 bottom, 4 none) and projected.
void project(Mem& m, std::uint32_t b, std::uint32_t a, int stage) {
  const double z = m.rf(b + 8), x = m.rf(b), y = m.rf(b + 4);
  const double left = m.rd(m.g(0x211e6c)), right = m.rd(m.g(0x211e64)), top = m.rd(m.g(0x211e84)),
               bottom = m.rd(m.g(0x211e8c));
  std::uint32_t clip = 0;
  switch (stage) {
    case 0:
      if (!(x >= z * left)) clip = 2;
      else if (!(z * right >= x)) clip = 4;
      else if (!(y >= z * top)) clip = 8;
      else if (!(z * bottom >= y)) clip = 0x10;
      break;
    case 1:
      if (x > z * right) clip = 4;
      else if (!(y >= z * top)) clip = 8;
      else if (!(z * bottom >= y)) clip = 0x10;
      break;
    case 2:
      if (!(y >= z * top)) clip = 8;
      else if (!(z * bottom >= y)) clip = 0x10;
      break;
    case 3:
      if (y > z * bottom) clip = 0x10;
      break;
    default: break;
  }
  m.w32(b + 0xc, clip);
  if (clip) return;
  const double inv = 1.0 / z;
  std::int32_t depth = truncate_to_int(inv * 1048575.0);  // 0x1024e4 and its copies
  if (depth > 0xfffff) depth = 0xfffff;
  m.w32(a + 8, std::uint32_t(depth));
  const std::int32_t sx = truncate_to_int(x * m.rd(m.g(0x211e74)) * inv + 0.5 + double(i32(m, m.g(0x211ecc))));
  m.w32(a, std::uint32_t(sx));
  if (sx < i32(m, m.g(0x211efc))) clip |= 0x20;
  else if (sx > i32(m, m.g(0x211ee0))) clip |= 0x40;
  const std::int32_t sy = truncate_to_int(y * m.rd(m.g(0x211e7c)) * inv + 0.5 + double(i32(m, m.g(0x211ec8))));
  m.w32(a + 4, std::uint32_t(sy));
  if (sy < i32(m, m.g(0x211f18))) clip |= 0x80;
  else if (sy > i32(m, m.g(0x211edc))) clip |= 0x100;
  m.w32(b + 0xc, clip);
}

enum Plane { Near, Left, Right, Top, Bottom };

// A view corner is on the inside of a plane (as each clipper's compare decides, NaN included).
bool inside(Mem& m, Plane plane, std::uint32_t b) {
  const double x = m.rf(b), y = m.rf(b + 4), z = m.rf(b + 8);
  switch (plane) {
    case Near: return !(1.0 > z);
    case Left: return !(x < z * m.rd(m.g(0x211e6c)) || x != x || z != z);
    case Right: return !(x >= z * m.rd(m.g(0x211e64)));
    case Top: return !(y < z * m.rd(m.g(0x211e84)) || y != y || z != z);
    default: return !(y >= z * m.rd(m.g(0x211e8c)));
  }
}
// The crossing is computed from the corner further inside: keep (cur, next) or swap.
bool keep_order(Mem& m, Plane plane, std::uint32_t cur, std::uint32_t next) {
  switch (plane) {
    case Near: return m.rf(cur + 8) >= m.rf(next + 8);
    case Left: return m.rf(cur) >= m.rf(next);
    case Right: return !(m.rf(cur) > m.rf(next));
    case Top: return m.rf(cur + 4) >= m.rf(next + 4);
    default: return !(m.rf(cur + 4) > m.rf(next + 4));
  }
}
bool is_zero(double d) { return d == 0.0; }

// One 3D clipper: returns the clip codes of the corners kept (or-ed).
std::uint32_t clip3d(Mem& m, Plane plane, std::uint32_t kind, std::int32_t& count, std::uint32_t in_a, std::uint32_t out_a,
                     std::uint32_t in_b, std::uint32_t out_b) {
  const std::int32_t n = count;
  std::int32_t out = 0;
  std::uint32_t ored = 0;
  bool cur_in = inside(m, plane, in_b);
  for (std::int32_t i = 0; i < n; ++i) {
    const std::uint32_t cb = in_b + 0x10 * std::uint32_t(i), nb = cb + 0x10;
    const std::uint32_t ca = in_a + 0x1c * std::uint32_t(i), na = ca + 0x1c;
    const bool next_in = inside(m, plane, nb);
    if (cur_in && next_in) m.w32(m.g(kMask), 0);
    if (!cur_in && !next_in) {
      cur_in = next_in;
      continue;
    }
    if (cur_in) {
      copy(m, out_a + 0x1c * std::uint32_t(out), ca, 7);
      copy(m, out_b + 0x10 * std::uint32_t(out), cb, 4);
      const std::uint32_t c = m.r32(out_b + 0x10 * std::uint32_t(out) + 0xc);
      ored |= c;
      m.w32(m.g(kMask), m.r32(m.g(kMask)) & c);
      ++out;
    }
    if (cur_in && next_in) {
      cur_in = next_in;
      continue;
    }
    std::uint32_t p = cb, q = nb, pa = ca, qa = na;
    if (!keep_order(m, plane, cb, nb)) {
      p = nb;
      q = cb;
      pa = na;
      qa = ca;
    }
    const std::uint32_t ob = out_b + 0x10 * std::uint32_t(out), oa = out_a + 0x1c * std::uint32_t(out);
    const double px = m.rf(p), py = m.rf(p + 4), pz = m.rf(p + 8);
    const double qx = m.rf(q), qy = m.rf(q + 4), qz = m.rf(q + 8);
    double t;
    int stage;
    if (plane == Near) {
      t = (1.0 - pz) / (qz - pz);
      m.wf(ob, float((qx - px) * t + px));
      m.wf(ob + 8, 1.0f);
      m.wf(ob + 4, float((qy - py) * t + py));
      stage = 0;
    } else if (plane == Left || plane == Right) {
      const double slope = m.rd(m.g(plane == Left ? 0x211e6c : 0x211e64));
      const double dx = qx - px, dz = qz - pz;
      double zz = px * dz - pz * dx;
      const double den = slope * dz - dx;
      if (!is_zero(den)) zz = zz / den;
      m.wf(ob + 8, float(zz));
      m.wf(ob, float(zz * slope));
      t = !is_zero(dz) ? (double(m.rf(ob + 8)) - pz) / dz : (double(m.rf(ob)) - px) / dx;
      m.wf(ob + 4, float((qy - py) * t + py));
      stage = plane == Left ? 1 : 2;
    } else {
      const double slope = m.rd(m.g(plane == Top ? 0x211e84 : 0x211e8c));
      const double dy = qy - py, dz = qz - pz;
      double zz = py * dz - pz * dy;
      const double den = slope * dz - dy;
      if (!is_zero(den)) zz = zz / den;
      m.wf(ob + 8, float(zz));
      m.wf(ob + 4, float(zz * slope));
      t = !is_zero(dz) ? (double(m.rf(ob + 8)) - pz) / dz : (double(m.rf(ob + 4)) - py) / dy;
      m.wf(ob, float((qx - px) * t + px));
      stage = plane == Top ? 3 : 4;
    }
    project(m, ob, oa, stage);
    const std::uint32_t c = m.r32(ob + 0xc);
    ored |= c;
    m.w32(m.g(kMask), m.r32(m.g(kMask)) & c);
    attributes(m, kind, oa, pa, qa, t);
    ++out;
    cur_in = next_in;
  }
  copy(m, out_b + 0x10 * std::uint32_t(out), out_b, 4);
  copy(m, out_a + 0x1c * std::uint32_t(out), out_a, 7);
  count = out;
  return ored;
}

enum Edge { ScreenLeft, ScreenRight, ScreenTop, ScreenBottom };

std::uint32_t y_codes(Mem& m, std::int32_t y) {
  if (y < i32(m, m.g(0x211f18))) return 0x80;
  if (y > i32(m, m.g(0x211edc))) return 0x100;
  return 0;
}

// One screen clipper (on screen corner records only).
std::uint32_t clip2d(Mem& m, Edge edge, std::uint32_t kind, std::int32_t& count, std::uint32_t in, std::uint32_t out_list) {
  const std::uint32_t bound_at = m.g(edge == ScreenLeft ? 0x211efc : edge == ScreenRight ? 0x211ee0 : edge == ScreenTop ? 0x211f18 : 0x211edc);
  const std::int32_t bound = i32(m, bound_at);
  const std::uint32_t axis = (edge == ScreenLeft || edge == ScreenRight) ? 0 : 4;
  const bool min_side = edge == ScreenLeft || edge == ScreenTop;
  auto in_of = [&](std::int32_t v) { return min_side ? v >= bound : v <= bound; };
  const std::int32_t n = count;
  std::int32_t out = 0;
  std::uint32_t ored = 0;
  auto add_codes = [&](std::uint32_t c) {
    ored |= c;
    m.w32(m.g(kMask), m.r32(m.g(kMask)) & c);
  };
  for (std::int32_t i = 0; i < n; ++i) {
    std::uint32_t cur = in + 0x1c * std::uint32_t(i), next = cur + 0x1c;
    const std::int32_t cv = i32(m, cur + axis), nv = i32(m, next + axis);
    if (in_of(cv) && in_of(nv)) m.w32(m.g(kMask), 0);
    if (!in_of(cv) && !in_of(nv)) continue;
    if (in_of(cv)) {
      const std::uint32_t o = out_list + 0x1c * std::uint32_t(out);
      copy(m, o, cur, 7);
      switch (edge) {
        case ScreenLeft: add_codes((i32(m, o) > i32(m, m.g(0x211ee0)) ? 0x40u : 0u) | y_codes(m, i32(m, o + 4))); break;
        case ScreenRight: add_codes(y_codes(m, i32(m, o + 4))); break;
        case ScreenTop: add_codes(i32(m, m.g(0x211edc)) >= i32(m, o + 4) ? 0u : 0x100u); break;
        default: break;
      }
      ++out;
    }
    if (cv == bound || nv == bound) continue;
    if (in_of(cv) && in_of(nv)) continue;
    std::uint32_t p = cur, q = next;
    const bool keep = min_side ? cv >= nv : cv <= nv;
    if (!keep) {
      p = next;
      q = cur;
    }
    const std::uint32_t o = out_list + 0x1c * std::uint32_t(out);
    const std::int32_t pv = i32(m, p + axis);
    const double t = double(std::int32_t(std::uint32_t(bound) - std::uint32_t(pv))) /
                     double(std::int32_t(std::uint32_t(i32(m, q + axis)) - std::uint32_t(pv)));
    m.w32(o + axis, std::uint32_t(bound));
    const std::uint32_t other = axis ^ 4;
    const std::int32_t d = std::int32_t(std::uint32_t(i32(m, q + other)) - std::uint32_t(i32(m, p + other)));
    const std::int32_t ov = truncate_to_int(double(d) * t + double(i32(m, p + other)));
    m.w32(o + other, std::uint32_t(ov));
    if (edge == ScreenLeft || edge == ScreenRight) add_codes(y_codes(m, ov));
    const std::int32_t dd = std::int32_t(std::uint32_t(i32(m, q + 8)) - std::uint32_t(i32(m, p + 8)));
    m.w32(o + 8, std::uint32_t(truncate_to_int(double(dd) * t + double(i32(m, p + 8)))));
    attributes(m, kind, o, p, q, t);
    ++out;
  }
  copy(m, out_list + 0x1c * std::uint32_t(out), out_list, 7);
  count = out;
  m.w32(bound_at, std::uint32_t(bound));
  return ored;
}

}  // namespace

std::uint32_t clip_polygon(Mem& m, std::uint32_t style, std::int32_t& count) {
  const std::uint32_t kind = style & 0x1f;
  std::uint32_t a = m.g(0x26184c), a2 = m.g(0x2612d4), b = m.g(0x261dc4), b2 = m.g(0x260fb4);
  std::uint32_t codes = m.r32(m.g(0x2369bc));
  std::int32_t n = count;
  static const Plane kPlanes[5] = {Near, Left, Right, Top, Bottom};
  static const std::uint32_t kRemaining[5] = {0x1e, 0x1c, 0x18, 0x10, 0x1e0};
  if (codes & 0x1f) {
    for (int k = 0; k < 5; ++k) {
      if (!(codes & (1u << k))) continue;
      m.w32(m.g(kMask), kRemaining[k]);
      codes = clip3d(m, kPlanes[k], kind, n, a, a2, b, b2);
      if (n < 3) return 0;
      if (m.r32(m.g(kMask)) != 0) return 0;
      std::swap(a, a2);
      std::swap(b, b2);
    }
  }
  if (codes & 0x1e0) {
    static const Edge kEdges[4] = {ScreenLeft, ScreenRight, ScreenTop, ScreenBottom};
    static const std::uint32_t kRemaining2[4] = {0x1c0, 0x180, 0x100, 0};
    for (int k = 0; k < 4; ++k) {
      if (!(codes & (0x20u << k))) continue;
      if (k < 3) m.w32(m.g(kMask), kRemaining2[k]);
      codes = clip2d(m, kEdges[k], kind, n, a, a2);
      if (n < 3) return 0;
      if (k < 3 && m.r32(m.g(kMask)) != 0) return 0;
      std::swap(a, a2);
    }
  }
  count = n;
  return a;
}

}  // namespace afu::space
