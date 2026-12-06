// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/raster.h"

#include <utility>

namespace afu::space {

namespace {

// The triangle being set up.
constexpr std::uint32_t kTop = 0x236f2c, kMid = 0x236f28, kBottom = 0x236f24, kDesc = 0x236f50;
constexpr std::uint32_t kArea = 0x236f1c, kFlip = 0x236f20, kInvArea = 0x236f34;
constexpr std::uint32_t kDxTB = 0x236f40, kDxTM = 0x236f48, kDxMB = 0x236f38;
constexpr std::uint32_t kDyTM = 0x236f44, kDyMB = 0x236f30, kDyTB = 0x236f3c;
constexpr std::uint32_t kGx = 0x236f4c, kGy = 0x236f18;

struct Tri {
  Mem& m;
  std::int32_t g(std::uint32_t original) { return std::int32_t(m.r32(m.g(original))); }
  void s(std::uint32_t original, std::int32_t v) { m.w32(m.g(original), std::uint32_t(v)); }
  std::uint32_t p(std::uint32_t original) { return m.r32(m.g(original)); }
  std::int32_t at(std::uint32_t a) { return std::int32_t(m.r32(a)); }
  void put(std::uint32_t a, std::int32_t v) { m.w32(a, std::uint32_t(v)); }
  std::uint32_t desc() { return p(kDesc); }

  static std::int32_t mul(std::int32_t a, std::int32_t b) { return std::int32_t(std::uint32_t(a) * std::uint32_t(b)); }
  static std::int32_t sub(std::int32_t a, std::int32_t b) { return std::int32_t(std::uint32_t(a) - std::uint32_t(b)); }
  // (a·b) >> n of the 64-bit product, low 32 bits (imul; shrd).
  static std::int32_t mulshr(std::int32_t a, std::int32_t b, int n) {
    return std::int32_t(std::uint32_t(std::uint64_t(std::int64_t(a) * std::int64_t(b)) >> n));
  }
  // (a << 16) / b on 64 bits (shrd; sar; idiv), the quotient's low 32 bits.
  static std::int32_t fixdiv(std::int32_t a, std::int32_t b) {
    if (b == 0) return 0;  // (the original traps; its callers never get here with 0)
    return std::int32_t(std::uint32_t(std::int64_t(a) * 65536 / b));
  }

  // 0xbcfc8: the corners sorted from the top (ties: from the left), the deltas, the doubled area.
  std::int32_t sort() {
    std::uint32_t a = p(kTop), b = p(kMid), c = p(kBottom);
    auto y = [&](std::uint32_t v) { return at(v + 4); };
    auto x = [&](std::uint32_t v) { return at(v); };
    std::uint32_t t, mm, bo;
    if (y(a) > y(b)) {
      if (y(a) <= y(c)) { t = b; mm = a; bo = c; }
      else if (y(c) >= y(b)) { t = b; mm = c; bo = a; }
      else { t = c; mm = b; bo = a; }
    } else {
      if (y(b) <= y(c)) { t = a; mm = b; bo = c; }
      else if (y(c) >= y(a)) { t = a; mm = c; bo = b; }
      else { t = c; mm = a; bo = b; }
    }
    if (y(t) == y(mm)) {
      if (x(t) > x(mm)) std::swap(t, mm);
      if (y(t) == y(bo)) {
        if (x(t) > x(bo)) {
          const std::uint32_t old_t = t, old_m = mm;
          t = bo;
          mm = old_t;
          bo = old_m;
        } else if (x(mm) > x(bo)) {
          std::swap(mm, bo);
        }
      }
    } else if (y(mm) == y(bo)) {
      if (x(mm) > x(bo)) std::swap(mm, bo);
    }
    s(kDxTM, sub(x(mm), x(t)));
    s(kDxTB, sub(x(bo), x(t)));
    s(kDxMB, sub(x(bo), x(mm)));
    s(kDyTM, sub(y(mm), y(t)));
    s(kDyMB, sub(y(bo), y(mm)));
    s(kDyTB, sub(y(bo), y(t)));
    const std::int32_t area = sub(mul(g(kDyTM), g(kDxTB)), mul(g(kDyTB), g(kDxTM)));
    s(kArea, area);
    m.w32(m.g(kTop), t);
    m.w32(m.g(kBottom), bo);
    m.w32(m.g(kMid), mm);
    return area;
  }

  // 0xbd1d8: the left and right edges.
  void edges() {
    const std::uint32_t d = desc();
    const std::int32_t tx = std::int32_t(std::uint32_t(at(p(kTop))) << 16);
    put(d + 0x18, tx);
    put(d + 0x14, tx);
    put(d + 0x20, std::int32_t(std::uint32_t(at(p(kMid))) << 16));
    put(d + 0x1c, fixdiv(g(kDxTB), g(kDyTB)));
    if (g(kDyTM) != 0) {
      put(d + 0x24, fixdiv(g(kDxTM), g(kDyTM)));
      if (g(kDyMB) != 0) put(d + 0x28, fixdiv(g(kDxMB), g(kDyMB)));
      return;
    }
    put(d + 0x28, fixdiv(g(kDxMB), g(kDyMB)));
    if (g(kFlip)) put(d + 0x18, at(d + 0x20));
    else put(d + 0x14, at(d + 0x20));
  }

  // 0xbd7e8: the start and steps of an attribute along the edges (64-bit 16.16 pairs).
  void edge_steps(std::uint32_t p0, std::uint32_t p1, std::uint32_t p2) {
    const std::int32_t gy = g(kGy), gx = g(kGx);
    put(p1, std::int32_t(std::uint32_t(gy) << 16));
    put(p2, std::int32_t(std::uint32_t(gy) << 16));
    put(p1 + 4, gy >> 16);
    put(p2 + 4, gy >> 16);
    if (gx == 0) {
      put(p0 + 4, 0);
      put(p0, 0);
      return;
    }
    const std::uint32_t d = desc();
    auto add64 = [&](std::uint32_t at64, std::int32_t step) {
      const std::int64_t prod = std::int64_t(gx) * std::int64_t(step);
      const std::uint64_t lo = m.r32(at64), hi = m.r32(at64 + 4);
      const std::uint64_t sum = ((hi << 32) | lo) + std::uint64_t(prod);
      m.w32(at64, std::uint32_t(sum));
      m.w32(at64 + 4, std::uint32_t(sum >> 32));
    };
    if (g(kFlip)) add64(p1, at(d + 0x1c));
    else if (g(kDyTM) != 0) {
      add64(p1, at(d + 0x24));
      if (g(kDyMB) != 0) add64(p2, at(d + 0x28));
    } else {
      add64(p1, at(d + 0x28));
    }
    put(p0, std::int32_t(std::uint32_t(gx) << 16));
    put(p0 + 4, gx >> 16);
  }

  // The plane gradients of an attribute with corner values t, mid, bottom (already scaled).
  void gradients(std::int32_t vt, std::int32_t vm, std::int32_t vb) {
    const std::int32_t x = sub(mul(sub(vb, vm), g(kDyTB)), mul(g(kDyMB), sub(vb, vt)));
    const std::int32_t y = sub(mul(sub(vm, vt), g(kDxTB)), mul(sub(vb, vt), g(kDxTM)));
    s(kGx, mulshr(x, g(kInvArea), 14));
    s(kGy, mulshr(y, g(kInvArea), 14));
  }

  // 0xbd394 (shade, +0x10) / 0xbd488 (fog, +0xc).
  void level(std::uint32_t field, std::uint32_t o0, std::uint32_t table, std::uint32_t o_tab, std::uint32_t o_start) {
    const std::int32_t vt = std::int32_t(std::uint32_t(at(p(kTop) + field)) + 0x800) >> 12;
    const std::int32_t vm = std::int32_t(std::uint32_t(at(p(kMid) + field)) + 0x800) >> 12;
    const std::int32_t vb = std::int32_t(std::uint32_t(at(p(kBottom) + field)) + 0x800) >> 12;
    gradients(vt, vm, vb);
    const std::uint32_t d = desc();
    edge_steps(d + o_start + 0x10, d + o_start + 8, d + o_start);
    put(d + o0, std::int32_t(0x80000000u));
    put(d + o0 + 4, std::int32_t(0x80000000u));
    put(d + o_tab, std::int32_t((std::uint32_t(vt) << 8) + m.g(table)));
    put(d + o_tab + 4, std::int32_t((std::uint32_t(vm) << 8) + m.g(table)));
    for (std::uint32_t o : {o_start + 0xc, o_start + 0x14, o_start + 4})
      put(d + o, std::int32_t(std::uint32_t(at(d + o)) << 8));
  }

  // 0xbd58c: the texture coordinates.
  void texture() {
    const std::uint32_t d = desc();
    const std::uint32_t tex = m.r32(d + 4);
    const std::int32_t width = at(tex + 0xc);
    auto rnd = [&](std::uint32_t v, std::uint32_t f) { return std::int32_t(std::uint32_t(at(v + f)) + 0x8000) >> 16; };
    std::int32_t ut = rnd(p(kTop), 0x14), um = rnd(p(kMid), 0x14);
    const std::int32_t ub = rnd(p(kBottom), 0x14);
    gradients(ut, um, ub);
    edge_steps(d + 0xa0, d + 0xac, d + 0xb8);
    const std::int32_t vt = rnd(p(kTop), 0x18), vm = rnd(p(kMid), 0x18), vb = rnd(p(kBottom), 0x18);
    gradients(vt, vm, vb);
    edge_steps(d + 0xc4, d + 0xd0, d + 0xdc);
    const std::int32_t base = at(tex + 0x14);
    ut = std::int32_t(std::uint32_t(ut) + std::uint32_t(mul(vt, width)) + std::uint32_t(base));
    put(d + 0xe8, ut);
    um = std::int32_t(std::uint32_t(um) + std::uint32_t(mul(vm, width)) + std::uint32_t(base));
    put(d + 0xec, um);
    const std::int32_t c8 = std::int32_t(std::uint32_t(mul(at(d + 0xc8), width)) + std::uint32_t(at(d + 0xa4)));
    const std::int32_t d4 = std::int32_t(std::uint32_t(mul(at(d + 0xd4), width)) + std::uint32_t(at(d + 0xb0)));
    const std::int32_t e0 = std::int32_t(std::uint32_t(mul(at(d + 0xe0), width)) + std::uint32_t(at(d + 0xbc)));
    for (std::uint32_t o = 0x90; o <= 0x9c; o += 4) put(d + o, std::int32_t(0x80000000u));
    put(d + 0xcc, width);
    put(d + 0xd8, width);
    put(d + 0xe4, width);
    put(d + 0xc8, c8);
    put(d + 0xd4, d4);
    put(d + 0xe0, e0);
  }

  // 0xbd12c.
  void setup() {
    const std::int32_t area = g(kArea);
    s(kInvArea, area ? std::int32_t(0x40000000 / std::int64_t(area)) : 0);
    const std::uint32_t d = desc();
    if (area > 0) {
      s(kFlip, 0);
      m.w8(d + 8, std::uint8_t(m.r8(d + 8) & 0xbf));
    } else {
      s(kFlip, 1);
      m.w8(d + 8, std::uint8_t(m.r8(d + 8) | 0x40));
    }
    put(d + 0xc, g(kDyTM));
    put(d + 0x10, g(kDyMB));
    edges();
    const std::uint32_t kind = m.r32(d + 8) & 0x1f;
    switch (kind) {
      case 1: case 2: shade(); fog(); texture(); break;
      case 3: fog(); shade(); break;
      case 4: case 7: shade(); break;
      case 5: case 6: shade(); texture(); break;
      case 8: case 9: fog(); texture(); break;
      case 10: case 11: texture(); break;
      default: break;
    }
  }
  void shade() { level(0x10, 0x40, 0x24e384, 0x60, 0x48); }
  void fog() { level(0xc, 0x68, 0x23c784, 0x88, 0x70); }

  // 0xbd2a4: the depth gradients.
  void depth() {
    const std::uint32_t d = desc();
    const std::int32_t dt = at(p(kTop) + 8), dm = at(p(kMid) + 8), db = at(p(kBottom) + 8);
    const std::int32_t x = sub(mul(g(kDyTB), sub(db, dm)), mul(g(kDyMB), sub(db, dt)));
    const std::int32_t y = sub(mul(g(kDxTB), sub(dm, dt)), mul(sub(db, dt), g(kDxTM)));
    put(d + 0x3c, mulshr(x, g(kInvArea), 19));
    const std::int32_t gy = mulshr(y, g(kInvArea), 19);
    put(d + 0x38, gy);
    put(d + 0x34, gy);
    auto add = [&](std::uint32_t o, std::int32_t step) {
      put(d + o, std::int32_t(std::uint32_t(at(d + o)) + std::uint32_t(mulshr(at(d + 0x3c), step, 16))));
    };
    if (g(kFlip)) add(0x38, at(d + 0x1c));
    else if (g(kDyTM) != 0) {
      add(0x38, at(d + 0x24));
      if (g(kDyMB) != 0) add(0x34, at(d + 0x28));
    } else {
      add(0x38, at(d + 0x28));
    }
    put(d + 0x2c, std::int32_t(std::uint32_t(dt) << 11));
    put(d + 0x30, std::int32_t(std::uint32_t(dm) << 11));
  }
};

}  // namespace

void begin_frame(Mem& m) {
  m.w32(m.g(0x2369c8), 0);
  m.w32(m.g(0x2369c4), 0);
  m.w32(m.g(0x2369b8), 0);
  const std::uint32_t n = m.r32(m.g(0x211ee8));
  for (std::uint32_t k = 0; k < n; ++k) m.w8(m.g(0x236a14) + k, 0);
}

void draw_polygon(Mem& m, RasterHost& host, bool two_pass, std::uint32_t list, std::uint32_t colour, std::uint32_t style,
                  std::int32_t count, std::int32_t translucency) {
  Tri t{m};
  if (translucency >= 0x100) {
    if (translucency == 0x4000) return;
    const std::int32_t a = translucency >> 8;
    t.s(0x236f14, std::int32_t(m.g(0x245f84) + std::uint32_t(a << 9)));
    t.s(0x236f10, std::int32_t(m.g(0x245f84) + std::uint32_t((0x40 - a) << 9)));
    style |= 0x20;
  }
  t.s(0x236e1c, std::int32_t(style));
  t.s(0x236e18, std::int32_t(colour));
  t.s(kDesc, std::int32_t(m.g(0x236e14)));
  t.s(0x236f04, t.g(0x236f14));
  t.s(0x236f08, t.g(0x236f10));
  std::uint32_t corner = list + 0x1c;
  std::int32_t left = count - 3;
  for (;;) {
    m.w32(m.g(kMid), corner);
    corner += 0x1c;
    m.w32(m.g(kTop), list);
    m.w32(m.g(kBottom), corner);
    if (t.sort() != 0) {
      t.setup();
      if (!two_pass) t.depth();
      const std::int32_t ty = t.at(t.p(kTop) + 4);
      const std::int32_t by = t.at(t.p(kBottom) + 4);
      if (ty < by) {
        t.s(0x236f54, std::int32_t(std::uint32_t(t.mul(t.g(0x211f14), ty)) + t.p(0x2114ac) + t.p(0x211ed8)));
        if (!two_pass) {
          t.s(0x236f58, std::int32_t(t.p(0x236f0c) + std::uint32_t(t.mul(t.g(0x211ed4), ty)) * 4));
          t.s(0x236f5c, std::int32_t(m.g(0x236a14) + std::uint32_t(ty)));
        }
        host.spans(two_pass, by - ty + 1);
        t.s(0x2369b8, t.g(0x2369b8) + 1);
      }
    }
    if (left-- == 0) break;
  }
}

}  // namespace afu::space
