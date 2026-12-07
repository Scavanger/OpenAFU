// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/gfx.h"

#include "afu/space/stars.h"

namespace afu::space {

void gfx_set_colours(Mem& m, std::uint8_t main, std::uint8_t shadow) {
  m.w8(m.g(0x10532c), main);
  m.w8(m.g(0x10532d), shadow);
}

void gfx_save_state(Mem& m) {
  m.w32(m.g(0x105324), m.r32(m.g(0x1052f8)));
  m.w8(m.g(0x105330), m.r8(m.g(0x10532e)));
  m.w8(m.g(0x105331), m.r8(m.g(0x10532c)));
  m.w8(m.g(0x105332), m.r8(m.g(0x10532d)));
}

void gfx_restore_state(Mem& m) {
  m.w32(m.g(0x1052f8), m.r32(m.g(0x105324)));
  m.w8(m.g(0x10532e), m.r8(m.g(0x105330)));
  m.w8(m.g(0x10532c), m.r8(m.g(0x105331)));
  m.w8(m.g(0x10532d), m.r8(m.g(0x105332)));
}

void gfx_set_target(Mem& m, std::uint16_t n) {
  m.w8(m.g(0x10532e), std::uint8_t(n >> 8));
  m.w32(m.g(0x1052f8), m.r32(m.g(0x1052fc) + std::uint32_t(std::uint16_t((n & 0x3fff) << 2))));
}

namespace {

inline std::uint32_t lo16(std::uint32_t r, std::uint32_t v) { return (r & 0xffff0000u) | (v & 0xffff); }

// 0x33e76: glyphs of bytes. The header: [0] columns repeat, [1] rows, [2] first code, [4] glyph
// size (word), [6] fixed width (byte, 0 = each glyph's own), [8] cell width; glyphs from +9.
void text_bytes(Mem& m, std::uint32_t ebx, std::uint32_t y, std::uint32_t esi, std::uint8_t colour, std::uint32_t font) {
  m.w8(m.g(0x10532f), colour);
  m.w32(m.g(0x105338), m.r32(font));
  m.w32(m.g(0x10533c), m.r32(font + 4));
  const std::uint8_t cell = m.r8(font + 8);
  m.w8(m.g(0x105334), cell);
  const std::uint32_t base = font + 9;
  const std::uint32_t row0 = m.r32(m.g(0x150350) + y * 4);
  const std::uint32_t pitch = m.r32(m.g(0x105340));
  const std::int32_t end = std::int32_t(m.r32(m.g(0x10534c)) + 0x4b000);
  for (;;) {
    const std::uint8_t c = m.r8(esi++);
    if (c == 0) break;
    if (c == 0xff) continue;
    const std::uint8_t first = m.r8(m.g(0x10533a));
    if (c < first) continue;
    const std::uint32_t glyph = base + std::uint16_t(std::uint16_t(std::uint8_t(c - first)) * m.r16(m.g(0x10533c)));
    std::uint8_t width = m.r8(glyph);
    m.w8(m.g(0x105336), width);
    if (m.r8(m.g(0x10533e)) != 0) width = m.r8(m.g(0x10533e));
    m.w16(m.g(0x105328), std::uint16_t(ebx));
    const std::uint32_t next = lo16(ebx, ebx + width);
    std::uint32_t src = glyph + 1;
    m.w8(m.g(0x105335), width);
    std::uint16_t rows = m.r8(m.g(0x105339));
    std::uint32_t edi = row0;
    for (;;) {
      std::uint16_t reps = m.r8(m.g(0x105338));
      std::uint32_t bx = lo16(ebx, m.r16(m.g(0x105328)));
      do {
        std::uint8_t n = m.r8(m.g(0x105335));
        do {
          m.w8(edi + bx, m.r8(src));
          bx = lo16(bx, bx + 1);
          ++src;
        } while (--n != 0);
        std::uint8_t skip = std::uint8_t(m.r8(m.g(0x105334)) - m.r8(m.g(0x105335)));
        while (skip != 0) {
          bx = lo16(bx, bx + 1);
          ++src;
          --skip;
        }
      } while (--reps != 0);
      edi += pitch;
      if (std::int32_t(edi) >= end) break;
      if (--rows == 0) break;
    }
    ebx = next;
  }
}

// 0x33f6d: glyphs of bits (8 pixels a byte, high bit first); codes below the first one advance by
// the difference (signed bytes), with no bottom-of-screen check.
void text_bits(Mem& m, std::uint32_t ebx, std::uint32_t y, std::uint32_t esi, std::uint8_t colour, std::uint32_t font) {
  m.w8(m.g(0x10532f), colour);
  m.w32(m.g(0x105338), m.r32(font));
  m.w32(m.g(0x10533c), m.r32(font + 4));
  const std::uint32_t base = font + 9;
  const std::uint32_t row0 = m.r32(m.g(0x150350) + y * 4);
  const std::uint32_t pitch = m.r32(m.g(0x105340));
  for (;;) {
    const std::uint8_t c = m.r8(esi++);
    if (c == 0) break;
    if (c == 0xff) continue;
    const std::uint8_t first = m.r8(m.g(0x10533a));
    const std::uint8_t d = std::uint8_t(c - first);
    if (std::int8_t(c) < std::int8_t(first)) {
      ebx = lo16(ebx, ebx + std::uint16_t(-std::int16_t(std::int8_t(d))));
      continue;
    }
    const std::uint32_t glyph = base + std::uint16_t(std::uint16_t(d) * m.r16(m.g(0x10533c)));
    std::uint8_t width = m.r8(glyph);
    if (m.r8(m.g(0x10533e)) != 0) width = m.r8(m.g(0x10533e));
    m.w16(m.g(0x105328), std::uint16_t(ebx));
    const std::uint32_t next = lo16(ebx, ebx + width);
    std::uint32_t src = glyph + 1;
    std::uint16_t rows = m.r8(m.g(0x105339));
    const std::uint8_t ink = m.r8(m.g(0x10532f));
    std::uint32_t edi = row0;
    do {
      std::uint16_t bytes = m.r8(m.g(0x105338));
      std::uint32_t bx = lo16(ebx, m.r16(m.g(0x105328)));
      do {
        std::uint8_t bits = m.r8(src);
        if (bits == 0) {
          bx = lo16(bx, bx + 8);
        } else {
          for (int k = 0; k < 8; ++k) {
            if (bits & 0x80) m.w8(edi + bx, ink);
            bits = std::uint8_t(bits << 1);
            bx = lo16(bx, bx + 1);
          }
        }
        ++src;
      } while (--bytes != 0);
      edi += pitch;
    } while (--rows != 0);
    ebx = next;
  }
}

void text_pass(Mem& m, std::uint32_t x, std::uint32_t y, std::uint32_t text, std::uint8_t colour) {
  const std::uint32_t font = m.r32(m.g(0x1052f8));
  if (m.r8(font + 7) & 1)
    text_bytes(m, x, y, text, colour, font);
  else
    text_bits(m, x, y, text, colour, font);
}

}  // namespace

void gfx_text(Mem& m, std::uint32_t x, std::uint32_t y, std::uint32_t text) {
  const std::uint8_t style = m.r8(m.g(0x10532e));
  if (style & 0xc0) text_pass(m, x + 1, (style & 0x40) ? y + 1 : y, text, m.r8(m.g(0x10532d)));
  text_pass(m, x, y, text, m.r8(m.g(0x10532c)));
}

void draw_sprite(Mem& m, std::uint32_t x, std::uint32_t y, std::uint32_t sprite) {
  // 0x32a00, register for register (16-bit arithmetic on 32-bit registers).
  auto s16 = [](std::uint32_t v) { return std::int16_t(std::uint16_t(v)); };
  auto rw = [&](std::uint32_t a) { return m.r16(m.g(a)); };
  auto ww = [&](std::uint32_t a, std::uint32_t v) { m.w16(m.g(a), std::uint16_t(v)); };
  std::uint32_t ebx = std::uint32_t(std::int32_t(std::int16_t(x))), edi = std::uint32_t(std::int32_t(std::int16_t(y)));
  const std::uint32_t esi = sprite;
  const std::uint16_t w = m.r16(esi), h = m.r16(esi + 2);
  ww(0x1041cc, 0);
  std::uint32_t eax = std::uint32_t(std::int32_t(std::int16_t(w))) >> 1;
  std::uint32_t edx = ebx - eax;
  eax = lo16(eax, w) + edx;
  if (s16(edx) > s16(rw(0x1041ac))) return;
  if (s16(eax) < s16(rw(0x1041a8))) return;
  ww(0x1041d4, edx);
  ww(0x1041d8, eax);
  eax = lo16(eax, h) >> 1;
  edx = edi - eax;
  eax = lo16(eax, h) + edx;
  if (s16(edx) > s16(rw(0x1041ae))) return;
  if (s16(eax) < s16(rw(0x1041aa))) return;
  ww(0x1041d6, edx);
  ww(0x1041da, eax);
  std::uint16_t ax = std::uint16_t(rw(0x1041a8) - rw(0x1041d4));
  std::uint16_t bx;
  if (s16(rw(0x1041a8)) < s16(rw(0x1041d4))) {
    bx = rw(0x1041d4);
    ax = 0;
  } else {
    bx = rw(0x1041a8);
    ww(0x1041cc, rw(0x1041cc) + ax);
  }
  std::uint16_t dx = std::uint16_t(rw(0x1041d8) - rw(0x1041ac));
  if (std::int32_t(std::int16_t(dx)) - 1 < 0) dx = 0;  // dec / jge
  else --dx;
  ax = std::uint16_t(ax + dx);
  if (!(std::int16_t(w) > std::int16_t(ax))) return;
  const std::uint16_t width = std::uint16_t(w - ax);
  ww(0x1041d2, ax);
  ww(0x1041ce, width);
  std::uint16_t cx = h;
  std::uint16_t di = rw(0x1041d6);
  const std::uint16_t a2 = std::uint16_t(rw(0x1041aa) - di);
  if (s16(rw(0x1041aa)) > s16(di)) {
    cx = std::uint16_t(cx - a2);
    ww(0x1041cc, rw(0x1041cc) + std::uint16_t(a2 * w));
    di = rw(0x1041aa);
  }
  const std::uint16_t y2m = std::uint16_t(rw(0x1041da) - 1);
  if (s16(y2m) > s16(rw(0x1041ae))) cx = std::uint16_t(cx - std::uint16_t(y2m - rw(0x1041ae)));
  if (std::int16_t(cx) <= 0) return;
  ww(0x1041d0, cx);
  // 0x32b3e: the copy.
  const std::uint32_t row = std::uint32_t(std::int32_t(std::int16_t(di)));
  const std::uint32_t left = std::uint32_t(std::int32_t(std::int16_t(bx)));
  std::uint32_t dst = left + m.r32(m.g(0x150350) + row * 4);
  std::uint32_t src = esi + 4 + std::uint32_t(std::int32_t(s16(rw(0x1041cc))));
  const std::int32_t cols = s16(rw(0x1041ce));
  const std::uint32_t src_skip = std::uint32_t(std::int32_t(s16(rw(0x1041d2))));
  const std::uint32_t dst_skip = m.r32(m.g(0x105340)) - std::uint32_t(cols);
  const std::uint8_t clear = m.r8(m.g(0x1041b0));
  std::uint16_t rows = rw(0x1041d0);
  do {
    for (std::int32_t k = cols; k > 0; --k) {
      const std::uint8_t b = m.r8(src++);
      if (b != clear) m.w8(dst, b);
      ++dst;
    }
    src += src_skip;
    dst += dst_skip;
  } while (--rows != 0);
}

void put_picture(Mem& m, std::int32_t x, std::int32_t y, std::uint32_t picture) {
  const std::int32_t w = std::int16_t(m.r16(picture)), h = std::int16_t(m.r16(picture + 2));
  const std::uint32_t pitch = m.r32(m.g(0x105340));
  std::uint32_t dst = m.r32(m.g(0x10534c)) + std::uint32_t(x) + std::uint32_t(y) * pitch;
  std::uint32_t src = picture + 4;
  for (std::int32_t r = 0; r < h; ++r) {
    for (std::int32_t k = 0; k < w; ++k) {
      const std::uint8_t b = m.r8(src++);
      if (b != 0x0d) m.w8(dst, b);
      ++dst;
    }
    dst += pitch - std::uint32_t(w);
  }
}

void draw_button_picture(Mem& m, std::uint32_t b) {
  const std::uint32_t pic = m.r32(b + (m.r8(b + 1) == 0 ? 0x38 : 0x3c));
  if (pic == 0) return;
  put_picture(m, std::int32_t(m.r32(b + 8)), std::int32_t(m.r32(b + 0xc)), pic);
  mark_dirty_rows(m, std::int32_t(m.r32(b + 8)), std::int32_t(m.r32(b + 0xc)), std::int32_t(m.r32(b + 0x10)), std::int32_t(m.r32(b + 0x14)));
}

}  // namespace afu::space
