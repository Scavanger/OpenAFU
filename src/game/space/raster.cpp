// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/gpu_capture.h"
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
  // 0xbe43c (flipped: the long edge on the left) / 0xbe504: the next row's edges, with depth;
  // 0xbe304 / 0xbe3a8 the same without depth. False: done.
  bool edge_step() {
    const std::uint32_t routine = gv(0x2370b0) - m.shift;
    const bool flipped = routine == 0xbe43c || routine == 0xbe304;
    const bool depth = routine == 0xbe43c || routine == 0xbe504;
    const std::uint32_t a4 = gv(0x2370a4), a8 = gv(0x2370a8);
    std::int32_t upper = at(0xc);
    if (upper != 0) {
      put(0xc, --upper);
      if (upper != 0) {
        if (flipped) { add(0x18, at(0x24)); add(0x14, at(0x1c)); }
        else { add(0x18, at(0x1c)); add(0x14, at(0x24)); }
        if (depth) add(0x2c, at(0x38));
        run_helper(a4);
        return true;
      }
      if (at(0x10) == 0) return false;
      if (flipped) {
        put(0x18, at(0x20));
        add(0x14, at(0x1c));
        if (depth) add(0x2c, at(0x38));
        run_helper(a4);
      } else {
        add(0x18, at(0x1c));
        if (depth) {
          put(0x2c, at(0x30));
          put(0x38, at(0x34));
        }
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
    if (depth) add(0x2c, at(0x38));
    run_helper(a4);
    return true;
  }
};

// The 100 span fillers (four tables of 48 at 0x18896c / 0x1888ac / 0x188aec / 0x188a2c, by the
// triangle's kind, shade and fog gradients, translucency and [0x16cad0]). They are one family:
// what differs is what makes a pixel.
struct FillerSpec {
  std::uint32_t address;
  std::uint8_t kind;       // the triangle kind (0: flat, also kind 4)
  bool shade_var, fog_var; // the light / fog row changes along the span
  bool doubled;            // [0x16cad0] == 1: each pixel drawn 2 x 2
  bool translucent;        // blended with the screen (d+0xf0 / d+0xf4 tables into 0x23db84)
  bool fog_none_check;     // a constant fog row equal to the table's first row skips the fog look-up
};
// With the z-buffer (0xbde24's tables).
const FillerSpec kFillers[] = {
    {0xcb580, 2, 0, 0, 1, 1, 0},
    {0xcb758, 2, 0, 1, 1, 1, 0},
    {0xcb94c, 2, 1, 0, 1, 1, 0},
    {0xcbb40, 2, 1, 1, 1, 1, 0},
    {0xcbd64, 9, 0, 0, 1, 1, 0},
    {0xcbf24, 9, 0, 1, 1, 1, 0},
    {0xcc108, 6, 0, 0, 1, 1, 0},
    {0xcc2c4, 6, 1, 0, 1, 1, 0},
    {0xcc4a4, 11, 0, 0, 1, 1, 0},
    {0xcc648, 1, 0, 0, 1, 1, 0},
    {0xcc818, 1, 0, 1, 1, 1, 0},
    {0xcca0c, 1, 1, 0, 1, 1, 0},
    {0xccbfc, 1, 1, 1, 1, 1, 0},
    {0xcce14, 8, 0, 0, 1, 1, 0},
    {0xccfc8, 8, 0, 1, 1, 1, 0},
    {0xcd1a4, 5, 0, 0, 1, 1, 0},
    {0xcd358, 5, 1, 0, 1, 1, 0},
    {0xcd530, 10, 0, 0, 1, 1, 0},
    {0xcd6c8, 3, 0, 0, 1, 1, 0},
    {0xcd834, 3, 0, 1, 1, 1, 0},
    {0xcd9f0, 3, 1, 0, 1, 1, 0},
    {0xcdba4, 3, 1, 1, 1, 1, 0},
    {0xcdd7c, 7, 0, 0, 1, 1, 0},
    {0xcded0, 7, 1, 0, 1, 1, 0},
    {0xce06c, 0, 0, 0, 1, 1, 0},
    {0xce1b0, 2, 0, 0, 1, 0, 1},
    {0xce380, 2, 0, 1, 1, 0, 0},
    {0xce508, 2, 1, 0, 1, 0, 1},
    {0xce728, 2, 1, 1, 1, 0, 0},
    {0xce8d8, 9, 0, 0, 1, 0, 1},
    {0xcea80, 9, 0, 1, 1, 0, 0},
    {0xcebf4, 6, 0, 0, 1, 0, 0},
    {0xced34, 6, 1, 0, 1, 0, 0},
    {0xceea4, 11, 0, 0, 1, 0, 0},
    {0xcefd0, 1, 0, 0, 1, 0, 1},
    {0xcf194, 1, 0, 1, 1, 0, 0},
    {0xcf32c, 1, 1, 0, 1, 0, 1},
    {0xcf550, 1, 1, 1, 1, 0, 0},
    {0xcf704, 8, 0, 0, 1, 0, 1},
    {0xcf8a0, 8, 0, 1, 1, 0, 0},
    {0xcfa10, 5, 0, 0, 1, 0, 0},
    {0xcfb4c, 5, 1, 0, 1, 0, 0},
    {0xcfcb8, 10, 0, 0, 1, 0, 0},
    {0xcfddc, 3, 0, 0, 1, 0, 0},
    {0xcfefc, 3, 0, 1, 1, 0, 0},
    {0xd0050, 3, 1, 0, 1, 0, 1},
    {0xd01f0, 3, 1, 1, 1, 0, 0},
    {0xd0360, 7, 0, 0, 1, 0, 0},
    {0xd0470, 7, 1, 0, 1, 0, 0},
    {0xd05a0, 0, 0, 0, 1, 0, 0},
    {0xd06a0, 2, 0, 0, 0, 1, 0},
    {0xd0854, 2, 0, 1, 0, 1, 0},
    {0xd0a30, 2, 1, 0, 0, 1, 0},
    {0xd0c10, 2, 1, 1, 0, 1, 0},
    {0xd0e1c, 9, 0, 0, 0, 1, 0},
    {0xd0fbc, 9, 0, 1, 0, 1, 0},
    {0xd1184, 6, 0, 0, 0, 1, 0},
    {0xd1324, 6, 1, 0, 0, 1, 0},
    {0xd14e8, 11, 0, 0, 0, 1, 0},
    {0xd1670, 1, 0, 0, 0, 1, 0},
    {0xd1820, 1, 0, 1, 0, 1, 0},
    {0xd1a04, 1, 1, 0, 0, 1, 0},
    {0xd1bdc, 1, 1, 1, 0, 1, 0},
    {0xd1dd8, 8, 0, 0, 0, 1, 0},
    {0xd1f70, 8, 0, 1, 0, 1, 0},
    {0xd2134, 5, 0, 0, 0, 1, 0},
    {0xd22c8, 5, 1, 0, 0, 1, 0},
    {0xd2488, 10, 0, 0, 0, 1, 0},
    {0xd2608, 3, 0, 0, 0, 1, 0},
    {0xd273c, 3, 0, 1, 0, 1, 0},
    {0xd28dc, 3, 1, 0, 0, 1, 0},
    {0xd2a78, 3, 1, 1, 0, 1, 0},
    {0xd2c30, 7, 0, 0, 0, 1, 0},
    {0xd2d64, 7, 1, 0, 0, 1, 0},
    {0xd2ee8, 0, 0, 0, 0, 1, 0},
    {0xd3010, 2, 0, 0, 0, 0, 1},
    {0xd31b8, 2, 0, 1, 0, 0, 0},
    {0xd3324, 2, 1, 0, 0, 0, 1},
    {0xd3520, 2, 1, 1, 0, 0, 0},
    {0xd36b4, 9, 0, 0, 0, 0, 1},
    {0xd3838, 9, 0, 1, 0, 0, 0},
    {0xd3990, 6, 0, 0, 0, 0, 0},
    {0xd3abc, 6, 1, 0, 0, 0, 0},
    {0xd3c10, 11, 0, 0, 0, 0, 0},
    {0xd3d38, 1, 0, 0, 0, 0, 1},
    {0xd44e4, 1, 0, 1, 0, 0, 0},
    {0xd4a9c, 1, 1, 0, 0, 0, 1},
    {0xd520c, 1, 1, 1, 0, 0, 0},
    {0xd5840, 8, 0, 0, 0, 0, 1},
    {0xd59bc, 8, 0, 1, 0, 0, 0},
    {0xd5b0c, 5, 0, 0, 0, 0, 0},
    {0xd5c34, 5, 1, 0, 0, 0, 0},
    {0xd5d84, 10, 0, 0, 0, 0, 0},
    {0xd5e98, 3, 0, 0, 0, 0, 0},
    {0xd5fb8, 3, 0, 1, 0, 0, 0},
    {0xd60ec, 3, 1, 0, 0, 0, 1},
    {0xd6260, 3, 1, 1, 0, 0, 0},
    {0xd63b8, 7, 0, 0, 0, 0, 0},
    {0xd64c8, 7, 1, 0, 0, 0, 0},
    {0xd65e0, 0, 0, 0, 0, 0, 0},
};

// Without depth (0xbe0ac's tables 0x188c6c / 0x188bac / 0x188dec / 0x188d2c): every pixel drawn.
const FillerSpec kFillersNoDepth[] = {
    {0xd66c0, 2, 0, 0, 1, 1, 0},
    {0xd67f8, 2, 0, 1, 1, 1, 0},
    {0xd695c, 2, 1, 0, 1, 1, 0},
    {0xd6abc, 2, 1, 1, 1, 1, 0},
    {0xd6c50, 9, 0, 0, 1, 1, 0},
    {0xd6d68, 9, 0, 1, 1, 1, 0},
    {0xd6eb0, 6, 0, 0, 1, 1, 0},
    {0xd6fc8, 6, 1, 0, 1, 1, 0},
    {0xd7110, 11, 0, 0, 1, 1, 0},
    {0xd7218, 1, 0, 0, 1, 1, 0},
    {0xd7344, 1, 0, 1, 1, 1, 0},
    {0xd74a4, 1, 1, 0, 1, 1, 0},
    {0xd7604, 1, 1, 1, 1, 1, 0},
    {0xd7790, 8, 0, 0, 1, 1, 0},
    {0xd78b0, 8, 0, 1, 1, 1, 0},
    {0xd79f8, 5, 0, 0, 1, 1, 0},
    {0xd7b18, 5, 1, 0, 1, 1, 0},
    {0xd7c5c, 10, 0, 0, 1, 1, 0},
    {0xd7d68, 3, 0, 0, 1, 1, 0},
    {0xd7e38, 3, 0, 1, 1, 1, 0},
    {0xd7f48, 3, 1, 0, 1, 1, 0},
    {0xd8074, 3, 1, 1, 1, 1, 0},
    {0xd81c4, 7, 0, 0, 1, 1, 0},
    {0xd8298, 7, 1, 0, 1, 1, 0},
    {0xd8398, 0, 0, 0, 1, 1, 0},
    {0xd8470, 2, 0, 0, 1, 0, 1},
    {0xd85b0, 2, 0, 1, 1, 0, 0},
    {0xd86b4, 2, 1, 0, 1, 0, 1},
    {0xd8838, 2, 1, 1, 1, 0, 0},
    {0xd8964, 9, 0, 0, 1, 0, 1},
    {0xd8a94, 9, 0, 1, 1, 0, 0},
    {0xd8b9c, 6, 0, 0, 1, 0, 0},
    {0xd8c7c, 6, 1, 0, 1, 0, 0},
    {0xd8d80, 11, 0, 0, 1, 0, 0},
    {0xd8e50, 1, 0, 0, 1, 0, 1},
    {0xd8f88, 1, 0, 1, 1, 0, 0},
    {0xd9088, 1, 1, 0, 1, 0, 1},
    {0xd9200, 1, 1, 1, 1, 0, 0},
    {0xd9328, 8, 0, 0, 1, 0, 1},
    {0xd9450, 8, 0, 1, 1, 0, 0},
    {0xd9554, 5, 0, 0, 1, 0, 0},
    {0xd9630, 5, 1, 0, 1, 0, 0},
    {0xd9730, 10, 0, 0, 1, 0, 0},
    {0xd97f8, 3, 0, 0, 1, 0, 0},
    {0xd98d4, 3, 0, 1, 1, 0, 0},
    {0xd9994, 3, 1, 0, 1, 0, 1},
    {0xd9aa4, 3, 1, 1, 1, 0, 0},
    {0xd9b8c, 7, 0, 0, 1, 0, 0},
    {0xd9c60, 7, 1, 0, 1, 0, 0},
    {0xd9d18, 0, 0, 0, 1, 0, 0},
    {0xd9dc0, 2, 0, 0, 0, 1, 0},
    {0xd9ed8, 2, 0, 1, 0, 1, 0},
    {0xda024, 2, 1, 0, 0, 1, 0},
    {0xda170, 2, 1, 1, 0, 1, 0},
    {0xda2e4, 9, 0, 0, 0, 1, 0},
    {0xda3e0, 9, 0, 1, 0, 1, 0},
    {0xda510, 6, 0, 0, 0, 1, 0},
    {0xda60c, 6, 1, 0, 0, 1, 0},
    {0xda73c, 11, 0, 0, 0, 1, 0},
    {0xda830, 1, 0, 0, 0, 1, 0},
    {0xda93c, 1, 0, 1, 0, 1, 0},
    {0xdaa7c, 1, 1, 0, 0, 1, 0},
    {0xdabbc, 1, 1, 1, 0, 1, 0},
    {0xdad2c, 8, 0, 0, 0, 1, 0},
    {0xdae2c, 8, 0, 1, 0, 1, 0},
    {0xdaf58, 5, 0, 0, 0, 1, 0},
    {0xdb054, 5, 1, 0, 0, 1, 0},
    {0xdb180, 10, 0, 0, 0, 1, 0},
    {0xdb26c, 3, 0, 0, 0, 1, 0},
    {0xdb32c, 3, 0, 1, 0, 1, 0},
    {0xdb424, 3, 1, 0, 0, 1, 0},
    {0xdb518, 3, 1, 1, 0, 1, 0},
    {0xdb64c, 7, 0, 0, 0, 1, 0},
    {0xdb6f8, 7, 1, 0, 0, 1, 0},
    {0xdb7e0, 0, 0, 0, 0, 1, 0},
    {0xdb890, 2, 0, 0, 0, 0, 1},
    {0xdb99c, 2, 0, 1, 0, 0, 0},
    {0xdba88, 2, 1, 0, 0, 0, 1},
    {0xdbbd4, 2, 1, 1, 0, 0, 0},
    {0xdbce0, 9, 0, 0, 0, 0, 1},
    {0xdbde0, 9, 0, 1, 0, 0, 0},
    {0xdbecc, 6, 0, 0, 0, 0, 0},
    {0xdbf8c, 6, 1, 0, 0, 0, 0},
    {0xdc074, 11, 0, 0, 0, 0, 0},
    {0xdc13c, 1, 0, 0, 0, 0, 1},
    {0xdc4d8, 1, 0, 1, 0, 0, 0},
    {0xdc83c, 1, 1, 0, 0, 0, 1},
    {0xdccdc, 1, 1, 1, 0, 0, 0},
    {0xdd0c8, 8, 0, 0, 0, 0, 1},
    {0xdd1c0, 8, 0, 1, 0, 0, 0},
    {0xdd2a8, 5, 0, 0, 0, 0, 0},
    {0xdd364, 5, 1, 0, 0, 0, 0},
    {0xdd448, 10, 0, 0, 0, 0, 0},
    {0xdd4fc, 3, 0, 0, 0, 0, 0},
    {0xdd5a4, 3, 0, 1, 0, 0, 0},
    {0xdd648, 3, 1, 0, 0, 0, 1},
    {0xdd724, 3, 1, 1, 0, 0, 0},
    {0xdd7ec, 7, 0, 0, 0, 0, 0},
    {0xdd884, 7, 1, 0, 0, 0, 0},
    {0xdd928, 0, 0, 0, 0, 0, 0},
};

struct Filler {
  bool chain;  // 0xdb32c / 0xd7e38: each pixel's fog look-up takes the previous pixel's result (the
               // original keeps it in the register that held the lit colour)
  bool depth, tex, shade, fog, shade_var, fog_var, zero_skip, doubled, translucent, fog_none_check;
};
bool filler_spec(const FillerSpec& k, bool depth, Filler& f);
bool filler_of(std::uint32_t original, Filler& f) {
  for (const FillerSpec& k : kFillers)
    if (k.address == original) return filler_spec(k, true, f);
  for (const FillerSpec& k : kFillersNoDepth)
    if (k.address == original) return filler_spec(k, false, f);
  return false;
}
bool filler_spec(const FillerSpec& k, bool depth, Filler& f) {
  {
    f.chain = k.address == 0xdb32c || k.address == 0xd7e38;
    f.depth = depth;
    const std::uint32_t kind = k.kind;
    f.tex = kind == 1 || kind == 2 || kind == 5 || kind == 6 || kind >= 8;
    f.shade = kind == 1 || kind == 2 || kind == 3 || kind == 5 || kind == 6 || kind == 7;
    f.fog = kind == 1 || kind == 2 || kind == 3 || kind == 8 || kind == 9;
    f.zero_skip = kind == 2 || kind == 6 || kind == 9 || kind == 11;  // texel 0 is see-through
    f.shade_var = k.shade_var;
    f.fog_var = k.fog_var;
    f.doubled = k.doubled;
    f.translucent = k.translucent;
    f.fog_none_check = k.fog_none_check;
    return true;
  }
}

// A span filler: for each row of the set-up triangle (0xbde24) the span from d+0x14 to d+0x18
// (16.16): z test against the row's z-buffer (cleared on the row's first use), the pixel from the
// texel or the triangle's colour ([0x23db84 + d+4]), through the light row (d+0x60) and the fog row
// (d+0x88), blended when translucent; the rows stepped by the routine at [0x2370b0].
void run_filler(Mem& m, const Filler& f) {
  Spans s{m, m.r32(m.g(0x236f50))};
  const std::uint32_t colour = f.tex ? 0 : m.r8(m.g(0x23db84) + std::uint32_t(s.at(4)));
  const std::uint32_t blend = m.g(0x23db84), fog_base = m.g(0x23c784);
  for (;;) {
    s.d = m.r32(m.g(0x236f50));
    const std::int32_t xl = s.at(0x14) >> 16;
    const std::int32_t w = (s.at(0x18) >> 16) - xl;
    if (w > 0) {
      if (f.depth) {
        const std::uint32_t mark = s.gv(0x236f5c);
        if (m.r8(mark) == 0) {
          const std::uint32_t n = s.gv(0x211eec), zrow = s.gv(0x236f58);
          m.w8(mark, 1);
          for (std::uint32_t k = 0; k < n; ++k) m.w32(zrow + 4 * k, 0);
        }
      }
      const std::uint32_t pitch = f.doubled ? s.gv(0x2114c0) : 0;
      std::uint32_t scr = s.gv(0x236f54) + std::uint32_t(xl) * (f.doubled ? 2u : 1u);
      std::uint32_t zp = f.depth ? s.gv(0x236f58) + std::uint32_t(xl) * 4 : 0;
      std::uint32_t z = f.depth ? std::uint32_t(s.at(0x2c)) : 0;
      const std::uint32_t zstep = f.depth ? std::uint32_t(s.at(0x3c)) : 0;
      std::uint32_t row = std::uint32_t(s.at(0x60)), lfrac = std::uint32_t(s.at(0x40));
      const std::uint32_t lstep = s.gv(0x2370c4), lfstep = s.gv(0x2370cc);
      std::uint32_t frow = std::uint32_t(s.at(0x88)), ffrac = std::uint32_t(s.at(0x68));
      const std::uint32_t fstep = s.gv(0x2370c8), ffstep = s.gv(0x2370d0);
      const bool no_fog = f.fog && !f.fog_var && f.fog_none_check && frow == fog_base;
      std::uint32_t tp = std::uint32_t(s.at(0xe8)), uf = std::uint32_t(s.at(0x90)), vf = std::uint32_t(s.at(0x94));
      const std::uint32_t us = s.gv(0x2370ac), vs = s.gv(0x2370b8), whole = s.gv(0x2370d8), width = s.gv(0x2370b4);
      std::uint32_t chained = f.chain ? m.r8(row + colour) : 0;
      for (std::int32_t k = 0; k < w; ++k) {
        const std::uint32_t src = f.tex ? m.r8(tp) : colour;
        if (!(f.zero_skip && src == 0) && (!f.depth || z > m.r32(zp))) {
          if (f.depth) m.w32(zp, z);
          std::uint32_t v = src;
          if (f.chain) {
            v = chained = m.r8(frow + chained);
          } else {
            if (f.shade) v = m.r8(row + v);
            if (f.fog && !no_fog) v = m.r8(frow + v);
          }
          if (f.translucent) {
            const std::int32_t dst = std::int8_t(m.r8(scr));
            const std::uint32_t a = m.r16(std::uint32_t(s.at(0xf0)) + std::uint32_t(dst * 2));
            const std::uint32_t b = m.r16(std::uint32_t(s.at(0xf4)) + v * 2);
            v = m.r8(blend + a + b);
          }
          if (GpuCapture* c = GpuCapture::active) c->pixel(scr, m.r8(scr), std::uint8_t(v));
          m.w8(scr, std::uint8_t(v));
          if (f.doubled) {
            m.w8(scr + 1, std::uint8_t(v));
            m.w8(scr + pitch, std::uint8_t(v));
            m.w8(scr + pitch + 1, std::uint8_t(v));
          }
        }
        zp += 4;
        scr += f.doubled ? 2 : 1;
        z += zstep;
        if (f.shade_var) {
          row += lstep;
          const std::uint32_t n = lfrac + lfstep;
          if (n < lfrac) row += 0x100;
          lfrac = n;
        }
        if (f.fog_var) {
          frow += fstep;
          const std::uint32_t n = ffrac + ffstep;
          if (n < ffrac) frow += 0x100;
          ffrac = n;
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
      if (f.fog_var) s.sv(0x2370d4, ffrac);
    }
    if (!s.edge_step()) break;
    s.sv(0x236f54, s.gv(0x236f54) + s.gv(0x211f14));
    if (f.depth) {
      s.sv(0x236f58, s.gv(0x236f58) + s.gv(0x211ed4) * 4);
      s.sv(0x236f5c, s.gv(0x236f5c) + 1);
    }
    const std::uint32_t left = s.gv(0x2370e4) - 1;
    s.sv(0x2370e4, left);
    if (left == 0) break;
  }
}

}  // namespace

static void fill_spans(Mem& m, RasterHost& host, std::int32_t rows, bool depth) {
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
  if (depth)
    s.sv(0x2370b0, m.g((m.r8(d + 8) & 0x40) ? 0xbe43c : 0xbe504));
  else
    s.sv(0x2370b0, m.g((m.r8(d + 8) & 0x40) ? 0xbe304 : 0xbe3a8));
  s.sv(0x2370e4, std::uint32_t(rows));
  s.sv(0x2370dc, flags);
  s.sv(0x236f50, d);
  const bool translucent = m.r8(d + 8) & 0x20;
  const std::uint32_t table = depth ? (s.gv(0x16cad0) == 1 ? (translucent ? 0x1888ac : 0x18896c) : (translucent ? 0x188a2c : 0x188aec))
                                    : (s.gv(0x16cad0) == 1 ? (translucent ? 0x188bac : 0x188c6c) : (translucent ? 0x188d2c : 0x188dec));
  const std::uint32_t target = m.r32(m.g(table) + index * 4) - m.shift;
  Filler f;
  const bool known = filler_of(target, f);
  if (GpuCapture* c = GpuCapture::active)
    c->filler(known, std::uint8_t(kind), f.depth, f.tex, f.shade, f.fog, f.zero_skip, f.translucent);
  if (known) run_filler(m, f);
  else host.filler(target);
}

void fill_triangle(Mem& m, RasterHost& host, std::int32_t rows) { fill_spans(m, host, rows, true); }
void fill_triangle_no_depth(Mem& m, RasterHost& host, std::int32_t rows) { fill_spans(m, host, rows, false); }

void begin_frame(Mem& m) {
  if (GpuCapture* c = GpuCapture::active) c->view_begins(m);
  m.w32(m.g(0x2369c8), 0);
  m.w32(m.g(0x2369c4), 0);
  m.w32(m.g(0x2369b8), 0);
  const std::uint32_t n = m.r32(m.g(0x211ee8));
  for (std::uint32_t k = 0; k < n; ++k) m.w8(m.g(0x236a14) + k, 0);
}

void draw_polygon(Mem& m, RasterHost& host, bool two_pass, std::uint32_t list, std::uint32_t colour, std::uint32_t style,
                  std::int32_t count, std::int32_t translucency) {
  Tri t{m};
  if (translucency == 0x4000) return;
  if (GpuCapture* c = GpuCapture::active) c->polygon(m, list, count, colour, style, translucency);
  if (translucency >= 0x100) {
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

void double_view(Mem& m) {
  if (std::int32_t(m.r32(m.g(0x16cad0))) < 2) return;
  const std::uint32_t blend = m.g(0x250484);
  auto b8 = [&](std::uint32_t a) { return m.r8(a); };
  std::uint32_t eax = m.r32(m.g(0x211ee8)) - 1;
  std::uint32_t ebx = m.r32(m.g(0x2114c0));
  eax *= ebx;
  std::uint32_t ebp = m.r32(m.g(0x211ed4)) - 1 + eax;
  eax = m.r32(m.g(0x2114ac)) + ebp;
  std::uint32_t esi = m.r32(m.g(0x211ed8)) + eax;
  std::uint32_t ecx = m.r32(m.g(0x211ed4));
  eax = m.r32(m.g(0x2114c0)) - ecx;
  std::uint32_t edx = esi + ebp;
  const std::uint32_t skip = eax, skip2 = eax + eax;
  std::uint32_t edi = edx;
  eax = 0;
  ebp = ecx;
  std::uint8_t al = b8(esi), ah = 0, cl = 0, ch = 0;
  ebx += edx;
  m.w8(edx, al);
  ebx -= 2;
  m.w8(edx + 1, al);
  --esi;
  m.w8(ebx + 2, al);
  edx -= 2;
  m.w8(ebx + 3, al);
  auto idx = [&] { return blend + (std::uint32_t(ah) << 8 | al); };
  while (--ebp != 0) {  // the bottom row
    cl = b8(esi);
    ah = cl;
    ch = m.r8(idx());
    --esi;
    m.w8(edx, cl);
    edx -= 2;
    m.w8(ebx, cl);
    ebx -= 2;
    m.w8(edx + 3, ch);
    al = cl;
    m.w8(ebx + 3, ch);
  }
  if (m.r32(m.g(0x16cad0)) == 2) {
    std::uint32_t rows = m.r32(m.g(0x211ee8));
    for (;;) {
      if (--rows == 0) return;
      esi -= skip;
      edx -= skip2;
      al = b8(esi);
      m.w8(edx, al);
      edi -= 2;
      m.w8(edx + 1, al);
      std::uint8_t keep = al;
      al = b8(edi + 2);
      ebx -= skip2;
      ah = keep;
      ebp = m.r32(m.g(0x211ed4));
      ebx -= 2;
      cl = m.r8(idx());
      --esi;
      m.w8(ebx + 2, cl);
      edx -= 2;
      m.w8(ebx + 3, cl);
      while (--ebp != 0) {
        cl = b8(esi);
        ah = cl;
        m.w8(edx, cl);
        al = b8(edi);
        al = m.r8(idx());
        m.w8(ebx, al);
        al = keep;
        ah = m.r8(idx());
        m.w8(edx + 1, ah);
        --esi;
        al = b8(edi + 1);
        edx -= 2;
        ebx -= 2;
        ch = m.r8(idx());
        edi -= 2;
        keep = cl;
        m.w8(ebx + 3, ch);
      }
      edi -= skip2;
    }
  }
  ebp = m.r32(m.g(0x211ee8));
  for (;;) {
    if (--ebp == 0) return;
    esi -= skip;
    edx -= skip2;
    ebx -= skip2;
    al = b8(esi);
    std::uint32_t n = m.r32(m.g(0x211ed4));
    m.w8(edx, al);
    ebx -= 2;
    m.w8(edx + 1, al);
    --esi;
    m.w8(ebx + 2, al);
    edx -= 2;
    m.w8(ebx + 3, al);
    while (--n != 0) {
      cl = b8(esi);
      --esi;
      m.w8(edx, cl);
      ah = cl;
      m.w8(ebx, cl);
      edx -= 2;
      ch = m.r8(idx());
      ebx -= 2;
      m.w8(edx + 3, ch);
      al = cl;
      m.w8(ebx + 3, ch);
    }
  }
}

}  // namespace afu::space
