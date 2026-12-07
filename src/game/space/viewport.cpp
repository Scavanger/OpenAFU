// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/viewport.h"

#include <cmath>
#include <cstring>

#include "afu/space/gfx.h"
#include "afu/space/math3d.h"
#include "afu/space/stars.h"

namespace afu::space {
namespace {

std::int32_t gi(Mem& m, std::uint32_t a) { return std::int32_t(m.r32(m.g(a))); }
void si(Mem& m, std::uint32_t a, std::int32_t v) { m.w32(m.g(a), std::uint32_t(v)); }
void sd(Mem& m, std::uint32_t a, double v) {
  std::uint64_t b;
  std::memcpy(&b, &v, 8);
  m.w32(m.g(a), std::uint32_t(b));
  m.w32(m.g(a) + 4, std::uint32_t(b >> 32));
}

}  // namespace

float angle_radians(Mem& m, std::int32_t angle) { return float(double(angle) * m.rd(m.g(0x101c78))); }

void view_layout(Mem& m) {
  std::int32_t edx = gi(m, 0x211f08), esi = gi(m, 0x211f10);
  std::int32_t ebx = std::int32_t(std::uint32_t(gi(m, 0x211f0c) - esi + 1) & 0xfffffff0u);
  si(m, 0x211f0c, esi + ebx - 1);
  std::int32_t eax = std::int32_t(std::uint32_t(gi(m, 0x211ef8) - edx + 1) & 0xfffffffcu);
  si(m, 0x211ef8, edx + eax - 1);
  std::int32_t ebp, edi;
  if (gi(m, 0x16cad0) != 0) {
    eax >>= 1;
    si(m, 0x211edc, eax - 1);
    edi = eax;
    si(m, 0x211f18, 0);
    si(m, 0x211efc, 0);
    si(m, 0x211ecc, (gi(m, 0x211f20) - esi) >> 1);
    const std::int32_t ecx = ebx >> 1;
    si(m, 0x211ec8, (gi(m, 0x211ee4) - edx) >> 1);
    ebx = ecx - 1;
    ebp = ecx;
    si(m, 0x211f14, gi(m, 0x16cad0) == 1 ? gi(m, 0x2114c0) * 2 : gi(m, 0x2114c0));
    si(m, 0x211ed8, edx * gi(m, 0x2114c0) + esi * gi(m, 0x2114b8));
  } else {
    ebx = gi(m, 0x211f0c);
    edi = gi(m, 0x2114c8);
    ebp = gi(m, 0x2114c4);
    si(m, 0x211edc, gi(m, 0x211ef8));
    si(m, 0x211efc, esi);
    si(m, 0x211ecc, gi(m, 0x211f20));
    si(m, 0x211f18, edx);
    si(m, 0x211ec8, gi(m, 0x211ee4));
    si(m, 0x211ed8, 0);  // ecx still holds [0x16cad0]
    si(m, 0x211f14, gi(m, 0x2114c0));
  }
  si(m, 0x211ef0, ebp * edi);
  si(m, 0x211eec, ebp);
  si(m, 0x211ec4, ebp * edi);
  si(m, 0x211ee0, ebx + 1);
  si(m, 0x211edc, gi(m, 0x211edc) + 1);
  si(m, 0x211ed4, ebp);
  si(m, 0x211ee8, edi);
  si(m, 0x211f10, esi);
  si(m, 0x211f08, edx);
}

void view_projection(Mem& m, std::int32_t fov) {
  si(m, 0x211ef4, fov);
  const std::int32_t half_w = (gi(m, 0x211ee0) - gi(m, 0x211efc) + 1) >> 1;
  const double t = std::tan(double(angle_radians(m, fov >> 1)));  // fptan
  const double d8 = double(half_w) / t;
  const double aspect = m.rd(m.g(0x2114b0));
  double x;
  if (!(1.0 >= aspect)) {  // below, or unordered
    sd(m, 0x211e74, aspect * d8);
    sd(m, 0x211e7c, d8);
    x = d8;
  } else if (1.0 == aspect) {
    sd(m, 0x211e7c, d8);
    sd(m, 0x211e74, d8);
    x = d8;
  } else {
    sd(m, 0x211e74, d8);
    x = d8 / aspect;
    sd(m, 0x211e7c, x);
  }
  x = m.rd(m.g(0x211e7c));
  si(m, 0x211f04, truncate_to_int(x * m.rd(m.g(0x101d20))));
  const double d0 = (x * m.rd(m.g(0x101d28)) * t) / double(fov);
  si(m, 0x211ed0, truncate_to_int(d0 * m.rd(m.g(0x101d30))));
  const double inv = 1.0 / d8;
  si(m, 0x211f00, gi(m, 0x211ed0) * 2);
  const std::int32_t ebx = gi(m, 0x211ecc), esi = gi(m, 0x211ec8);
  const std::int32_t l10 = gi(m, 0x211efc) - ebx, l1c = gi(m, 0x211ee0) - ebx + 1;
  const std::int32_t l18 = gi(m, 0x211f18) - esi, l20 = gi(m, 0x211edc) - esi + 1;
  sd(m, 0x211e6c, double(l10) * inv);
  sd(m, 0x211e64, double(l1c) * inv);
  sd(m, 0x211e84, double(l18) * inv);
  sd(m, 0x211e8c, double(l20) * inv);
}

void view_rectangle(Mem& m, float x0, float y0, float x1, float y1, float cx, float cy, std::int32_t fov) {
  const double w = double(gi(m, 0x2114c4)), h = double(gi(m, 0x2114c8));
  si(m, 0x211f10, truncate_to_int(w * double(x0)));
  const std::int32_t right = truncate_to_int(w * double(x1));
  si(m, 0x211f08, truncate_to_int(h * double(y0)));
  si(m, 0x211f0c, right - 1);
  const std::int32_t bottom = truncate_to_int(h * double(y1));
  si(m, 0x211ee4, truncate_to_int(h * double(cy)));
  si(m, 0x211ef8, bottom - 1);
  si(m, 0x211f20, truncate_to_int(w * double(cx)));
  view_layout(m);
  view_projection(m, fov);
}

void view_detail(Mem& m, std::uint32_t level) {
  m.w32(m.g(0x16cad0), level);
  view_layout(m);
  view_projection(m, gi(m, 0x211ef4));
}

std::uint32_t depth_buffer(Mem& m, Fallback& fallback) {
  std::int32_t size = gi(m, 0x2114c4) * gi(m, 0x2114c8) * 4;
  if (gi(m, 0x16cb74) != 0 && size > 1000000) size /= 4;
  if (size != gi(m, 0x16cb78)) {
    const std::uint32_t keep = m.r32(m.g(0x16cb84));
    si(m, 0x16cb78, size);
    if (keep == 0) {
      fallback.call(0x9a7bf, {m.r32(m.g(0x16cb7c))});  // free
      const std::uint32_t p = fallback.call(0x9a789, {std::uint32_t(size)});  // allocate
      m.w32(m.g(0x16cb7c), p);
      if (p == 0) {
        m.w32(m.g(0x16cb78), keep);
        return 1;
      }
    }
  }
  m.w32(m.g(0x236f0c), m.r32(m.g(0x16cb7c)));
  return 0;
}

void screen_view(Mem& m, Fallback& fallback) {
  si(m, 0x2114b8, 1);
  si(m, 0x2114bc, 0);
  si(m, 0x2114c0, 0x280);
  si(m, 0x2114c4, gi(m, 0x16839c));
  si(m, 0x2114c8, gi(m, 0x1683a0));
  si(m, 0x2114b0, 0);
  si(m, 0x2114b4, 0x3ff00000);
  m.w32(m.g(0x2114ac), m.r32(m.g(0x10534c)) + m.r32(m.g(0x1683a4)));
  if (depth_buffer(m, fallback) != 0) fallback.call(0x9a6a0, {});  // out of memory: fatal
}

void load_screen_picture(Mem& m, Fallback& fallback, std::uint32_t name) {
  const std::uint32_t res = fallback.call(0x2160c, {name, fallback.call(0x16894, {})});
  const std::uint32_t flag = std::uint32_t(std::int32_t(std::int8_t(fallback.call(0x5b1f0, {}))));
  fallback.call(0x14874, {res, 0x80, 0, flag});  // palette
  // memcpy 0xb2829, done here: declaring it would catch the copies of other routines in the frame.
  const std::uint32_t dst = m.r32(m.g(0x10534c));
  for (std::uint32_t k = 0; k < 0x4b000; k += 4) m.w32(dst + k, m.r32(res + 0x300 + k));
  fallback.call(0x21655, {res});
}

void toggle_view(Mem& m, Fallback& fallback) {
  const std::uint32_t screen = m.r32(m.g(0x1896a4));
  auto panels = [&](std::uint8_t v) {
    for (std::uint32_t i = 0; i < 6; ++i) {
      const std::uint32_t p = m.r32(m.r32(m.g(0x1896a4)) + i * 16 + 0x18);
      m.w8(p + 0x888, v);
      m.w8(p + 0x8dc, v);
    }
  };
  auto set_view = [&](std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1, std::int32_t w, std::int32_t h, std::int32_t off) {
    si(m, 0x16838c, x0);
    si(m, 0x168390, y0);
    si(m, 0x168394, x1);
    si(m, 0x168398, y1);
    si(m, 0x16839c, w);
    si(m, 0x1683a0, h);
    si(m, 0x1683a4, off);
  };
  auto view3d = [&] {
    screen_view(m, fallback);  // 0x9a6cf
    view_detail(m, m.r32(m.g(0x210e08)));  // 0xb966c
    view_rectangle(m, 0.0f, 0.0f, 1.0f, 1.0f, 0.5f, 0.5f, 0xaab);  // 0xb9744
  };
  if (m.r8(screen + 0x74) != 0) {
    m.w8(screen + 0x74, 0);
    set_view(0, 0x13, 0x280, 0x128, 0x281, 0x116, 0x2f80);
    panels(0);
    view3d();
  } else {
    m.w8(screen + 0x74, 1);
    set_view(0x13f, 0x17, 0x27f, 0xf3, 0x140, 0xdc, 0x3abf);
    clear_rows(m, 0, 0, 0x27f, 0x1df, 0);  // 0x14a94
    view3d();
    load_screen_picture(m, fallback, m.g(0xf94e3));  // 0x7a4f4
    clear_rows(m, 0x7d, 0x12e, 0x1dd, 0x1da, 0);
    mark_dirty_rows(m, 0x7d, 0x12e, 0x1dd, 0x1da);  // 0x345ba
    panels(1);
    const std::uint32_t list = m.r32(m.g(0x211380));
    for (std::uint32_t i = 0; i < m.r32(list); ++i) m.w8(m.r32(list + 0x10 + 4 * i) + 0x711, 0);
    draw_items(m, fallback, m.r32(m.g(0x1896a4)) + 0x14 + m.r32(m.g(0x210e18)) * 16);  // 0x31144
    mark_dirty_rows(m, 0, 0, 0x27f, 0x1df);
  }
  m.w8(m.g(0x210e04), 1);
}

}  // namespace afu::space
