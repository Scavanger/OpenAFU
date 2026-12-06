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

namespace {

// The edge walkers' attribute steps (0xbe5c8..0xbe9ec), by what they step.
enum Steps : unsigned { kShade = 1, kFog = 2, kTex = 4, kRestart = 8 };
unsigned helper_steps(std::uint32_t original) {
  switch (original) {
    case 0xbe9ec: return 0;
    case 0xbe82c: return kShade | kFog | kTex;
    case 0xbe984: return kFog | kShade;
    case 0xbe9c8: return kShade;
    case 0xbe8a0: return kShade | kTex;
    case 0xbe8f4: return kFog | kTex;
    case 0xbe94c: return kTex;
    case 0xbe820: return kRestart;
    case 0xbe5c8: return kRestart | kTex | kShade | kFog;
    case 0xbe7b8: return kRestart | kShade | kFog;
    case 0xbe7fc: return kRestart | kShade;
    case 0xbe660: return kRestart | kTex | kShade;
    case 0xbe6d8: return kRestart | kTex | kFog;
    case 0xbe758: return kRestart | kTex;
    default: return ~0u;
  }
}

struct Spans {
  Mem& m;
  std::uint32_t d;  // the descriptor
  std::int32_t at(std::uint32_t o) { return std::int32_t(m.r32(d + o)); }
  void put(std::uint32_t o, std::int32_t v) { m.w32(d + o, std::uint32_t(v)); }
  void add(std::uint32_t o, std::int32_t v) { put(o, std::int32_t(std::uint32_t(at(o)) + std::uint32_t(v))); }
  std::uint32_t gv(std::uint32_t original) { return m.r32(m.g(original)); }
  void sv(std::uint32_t original, std::uint32_t v) { m.w32(m.g(original), v); }

  // A row table pointer stepped by a 32-bit fraction: carry adds one row (0x100).
  void level_step(std::uint32_t frac, std::uint32_t step, std::uint32_t row, std::uint32_t whole) {
    const std::uint32_t f = std::uint32_t(at(frac)), s = std::uint32_t(at(step));
    const std::uint32_t sum = f + s;
    put(frac, std::int32_t(sum));
    add(row, std::int32_t(std::uint32_t(at(whole)) + (sum < f ? 0x100u : 0u)));
  }
  void tex_step() {
    const std::uint32_t u = std::uint32_t(at(0x90)), us = std::uint32_t(at(0xac));
    const std::uint32_t un = u + us;
    std::uint32_t inc = std::uint32_t(at(0xd4)) + (un < u ? 1u : 0u);
    put(0x90, std::int32_t(un));
    const std::uint32_t v = std::uint32_t(at(0x94)), vs = std::uint32_t(at(0xd0));
    const std::uint32_t vn = v + vs;
    put(0x94, std::int32_t(vn));
    if (vn < v) inc += std::uint32_t(at(0xd8));
    add(0xe8, std::int32_t(inc));
  }
  bool run_helper(std::uint32_t pointer) {
    const unsigned st = helper_steps(pointer - m.shift);
    if (st == ~0u) return false;
    if (st & kRestart) {
      put(0x14, at(0x20));
      if (st & kTex) {
        put(0xac, at(0xb8)); put(0xd0, at(0xdc)); put(0xd4, at(0xe0)); put(0xd8, at(0xe4));
        put(0x90, at(0x98)); put(0x94, at(0x9c)); put(0xe8, at(0xec));
      }
      if (st & kShade) { put(0x50, at(0x48)); put(0x54, at(0x4c)); put(0x40, at(0x44)); put(0x60, at(0x64)); }
      if (st & kFog) { put(0x78, at(0x70)); put(0x7c, at(0x74)); put(0x68, at(0x6c)); put(0x88, at(0x8c)); }
      return true;
    }
    if (st & kShade) level_step(0x40, 0x50, 0x60, 0x54);
    if (st & kFog) level_step(0x68, 0x78, 0x88, 0x7c);
    if (st & kTex) tex_step();
    return true;
  }
  // 0xbe43c (flipped: the long edge on the left) / 0xbe504: the next row's edges. False: done.
  bool edge_step() {
    const bool flipped = gv(0x2370b0) - m.shift == 0xbe43c;
    const std::uint32_t a4 = gv(0x2370a4), a8 = gv(0x2370a8);
    std::int32_t upper = at(0xc);
    if (upper != 0) {
      put(0xc, --upper);
      if (upper != 0) {
        if (flipped) { add(0x18, at(0x24)); add(0x14, at(0x1c)); }
        else { add(0x18, at(0x1c)); add(0x14, at(0x24)); }
        add(0x2c, at(0x38));
        run_helper(a4);
        return true;
      }
      if (at(0x10) == 0) return false;
      if (flipped) {
        put(0x18, at(0x20));
        add(0x14, at(0x1c));
        add(0x2c, at(0x38));
        run_helper(a4);
      } else {
        add(0x18, at(0x1c));
        put(0x2c, at(0x30));
        put(0x38, at(0x34));
        run_helper(a8);
      }
      return true;
    }
    std::int32_t lower = at(0x10);
    if (lower == 0) return false;
    put(0x10, --lower);
    if (lower == 0) return false;
    if (flipped) { add(0x14, at(0x1c)); add(0x18, at(0x28)); }
    else { add(0x18, at(0x1c)); add(0x14, at(0x28)); }
    add(0x2c, at(0x38));
    run_helper(a4);
    return true;
  }
};

// The span fillers native so far, by how they draw a pixel.
struct Filler {
  bool tex, shade_var, fixed_colour, zero_skip, raw, translucent;
};
bool filler_of(std::uint32_t original, Filler& f) {
  switch (original) {
    case 0xd5b0c: f = {true, false, false, false, false, false}; return true;   // textured, lit
    case 0xd5c34: f = {true, true, false, false, false, false}; return true;    // textured, lit, light varies
    case 0xd63b8: f = {false, false, true, false, false, false}; return true;   // one colour, lit
    case 0xd64c8: f = {false, true, true, false, false, false}; return true;    // one colour, light varies
    case 0xd3c10: f = {true, false, false, true, true, false}; return true;     // textured unlit, 0 see-through
    case 0xd2134: f = {true, false, false, false, false, true}; return true;    // translucent textured, lit
    case 0xd22c8: f = {true, true, false, false, false, true}; return true;     // ... light varies
    case 0xd14e8: f = {true, false, false, true, true, true}; return true;      // translucent textured unlit
    default: return false;
  }
}

void run_filler(Mem& m, const Filler& f) {
  Spans s{m, m.r32(m.g(0x236f50))};
  const std::uint32_t colour = f.fixed_colour ? m.r8(m.g(0x23db84) + std::uint32_t(s.at(4))) : 0;
  const std::uint32_t blend = m.g(0x23db84);
  for (;;) {
    s.d = m.r32(m.g(0x236f50));
    const std::int32_t xl = s.at(0x14) >> 16;
    const std::int32_t w = (s.at(0x18) >> 16) - xl;
    if (w > 0) {
      const std::uint32_t mark = s.gv(0x236f5c);
      if (m.r8(mark) == 0) {
        const std::uint32_t n = s.gv(0x211eec), zrow = s.gv(0x236f58);
        m.w8(mark, 1);
        for (std::uint32_t k = 0; k < n; ++k) m.w32(zrow + 4 * k, 0);
      }
      std::uint32_t scr = s.gv(0x236f54) + std::uint32_t(xl);
      std::uint32_t zp = s.gv(0x236f58) + std::uint32_t(xl) * 4;
      std::uint32_t z = std::uint32_t(s.at(0x2c));
      const std::uint32_t zstep = std::uint32_t(s.at(0x3c));
      std::uint32_t row = std::uint32_t(s.at(0x60));
      std::uint32_t lfrac = std::uint32_t(s.at(0x40));
      const std::uint32_t lstep = s.gv(0x2370c4), lfstep = s.gv(0x2370cc);
      std::uint32_t tp = std::uint32_t(s.at(0xe8)), uf = std::uint32_t(s.at(0x90)), vf = std::uint32_t(s.at(0x94));
      const std::uint32_t us = s.gv(0x2370ac), vs = s.gv(0x2370b8), whole = s.gv(0x2370d8), width = s.gv(0x2370b4);
      const std::uint32_t row_colour = f.fixed_colour && !f.shade_var ? m.r8(row + colour) : 0;
      for (std::int32_t k = 0; k < w; ++k) {
        const std::uint32_t src = f.tex ? m.r8(tp) : colour;
        if (!(f.zero_skip && src == 0) && z > m.r32(zp)) {
          m.w32(zp, z);
          std::uint32_t v = f.raw ? src : (f.fixed_colour && !f.shade_var) ? row_colour : m.r8(row + src);
          if (f.translucent) {
            const std::int32_t dst = std::int8_t(m.r8(scr));
            const std::uint32_t a = m.r16(std::uint32_t(s.at(0xf0)) + std::uint32_t(dst * 2));
            const std::uint32_t b = m.r16(std::uint32_t(s.at(0xf4)) + v * 2);
            v = m.r8(blend + a + b);
          }
          m.w8(scr, std::uint8_t(v));
        }
        zp += 4;
        ++scr;
        z += zstep;
        if (f.shade_var) {
          row += lstep;
          const std::uint32_t n = lfrac + lfstep;
          if (n < lfrac) row += 0x100;
          lfrac = n;
        }
        if (f.tex) {
          const std::uint32_t un = uf + us;
          std::uint32_t inc = whole + (un < uf ? 1u : 0u);
          uf = un;
          const std::uint32_t vn = vf + vs;
          if (vn < vf) inc += width;
          vf = vn;
          tp += inc;
        }
      }
      if (f.tex) {
        s.sv(0x2370c0, uf);
        s.sv(0x2370bc, vf);
      }
      if (f.shade_var) s.sv(0x2370e0, lfrac);
    }
    if (!s.edge_step()) break;
    s.sv(0x236f54, s.gv(0x236f54) + s.gv(0x211f14));
    s.sv(0x236f58, s.gv(0x236f58) + s.gv(0x211ed4) * 4);
    s.sv(0x236f5c, s.gv(0x236f5c) + 1);
    const std::uint32_t left = s.gv(0x2370e4) - 1;
    s.sv(0x2370e4, left);
    if (left == 0) break;
  }
}

}  // namespace

void fill_triangle(Mem& m, RasterHost& host, std::int32_t rows) {
  const std::uint32_t d = m.r32(m.g(0x236f50));
  Spans s{m, d};
  const std::uint32_t kind = m.r32(d + 8) & 0x1f;
  std::uint32_t index = kind * 4, flags = 0;
  auto shade = [&]() {
    s.sv(0x2370c4, std::uint32_t(s.at(0x5c)));
    s.sv(0x2370cc, std::uint32_t(s.at(0x58)));
    if (s.at(0x58) != 0 || s.at(0x5c) != 0) index += 2;
  };
  auto fog = [&]() {
    s.sv(0x2370c8, std::uint32_t(s.at(0x84)));
    s.sv(0x2370d0, std::uint32_t(s.at(0x80)));
    if (s.at(0x80) != 0 || s.at(0x84) != 0) index += 1;
  };
  auto tex = [&]() {
    s.sv(0x2370ac, std::uint32_t(s.at(0xa0)));
    s.sv(0x2370b4, std::uint32_t(s.at(0xcc)));
    s.sv(0x2370b8, std::uint32_t(s.at(0xc4)));
    s.sv(0x2370d8, std::uint32_t(s.at(0xc8)));
    if (s.gv(0x2370ac) != 0) flags += 1;
    if (s.gv(0x2370b8) != 0) flags += 2;
  };
  switch (kind) {
    case 1: case 2: shade(); fog(); tex(); break;
    case 3: fog(); shade(); break;
    case 5: case 6: shade(); tex(); break;
    case 7: shade(); break;
    case 8: case 9: fog(); tex(); break;
    case 10: case 11: tex(); break;
    default: break;
  }
  s.sv(0x2370a4, m.r32(m.g(0x16cbb8) + kind * 4));
  s.sv(0x2370a8, m.r32(m.g(0x16cb88) + kind * 4));
  s.sv(0x2370b0, m.g((m.r8(d + 8) & 0x40) ? 0xbe43c : 0xbe504));
  s.sv(0x2370e4, std::uint32_t(rows));
  s.sv(0x2370dc, flags);
  s.sv(0x236f50, d);
  const bool translucent = m.r8(d + 8) & 0x20;
  const std::uint32_t table = s.gv(0x16cad0) == 1 ? (translucent ? 0x1888ac : 0x18896c) : (translucent ? 0x188a2c : 0x188aec);
  const std::uint32_t target = m.r32(m.g(table) + index * 4) - m.shift;
  Filler f;
  if (filler_of(target, f)) run_filler(m, f);
  else host.filler(target);
}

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
