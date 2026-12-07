// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/decode.h"

namespace afu::space {
namespace {

std::uint16_t read_byte(Fallback& fb) { return std::uint16_t(fb.call(0x9a950, {})); }  // file byte (-1 at the end)

// 0xbf2f0: an extension block skipped. `esp` its entry stack pointer.
void skip_extension(Mem& m, Fallback& fb, std::uint32_t esp) {
  const std::uint32_t f = esp - 8 - 0x24;
  auto blocks = [&](std::uint16_t si) {  // sub-blocks, the first count already read
    for (;;) {
      if (si == 0xffff || si == 0) return;
      for (std::uint16_t bx = 0;;) {
        ++bx;
        read_byte(fb);
        if (!(bx < si)) break;
      }
      si = read_byte(fb);
    }
  };
  const std::uint16_t label = read_byte(fb);
  if (label == 1) {  // plain text
    if (fb.call(0x9a9ce, {f, 0xd}) != 0xd) return;
    blocks(read_byte(fb));
  } else if (label == 0xf9) {  // graphic control
    fb.call(0x9a9ce, {f + 0x1c, 6});
  } else if (label == 0xfe) {  // comment
    blocks(read_byte(fb));
  } else if (label == 0xff) {  // application
    if (fb.call(0x9a9ce, {f + 0x10, 0xc}) != 0xc) return;
    blocks(read_byte(fb));
  } else {  // one block
    const std::uint16_t si = read_byte(fb);
    if (si == 0) return;
    for (std::uint16_t bx = 0;;) {
      ++bx;
      read_byte(fb);
      if (!(bx < si)) break;
    }
  }
}

// 0xbedf4(code size, info): the LZW pixel data, rows (interlaced by info+6 bit 0x40) into info+0x10.
// The block bytes are read into the original's frame (esp - 0x150) and shifted there as consumed.
std::uint16_t decode_lzw(Mem& m, Fallback& fb, std::uint16_t code_size, std::uint32_t info, std::uint32_t esp) {
  const std::uint32_t f = esp - 0x150;  // its block buffer, 0..0xff
  const std::uint32_t line = m.g(0x237174), suffix = m.g(0x23a178), prefix = m.g(0x238178), stack = m.g(0x23b178);
  if (std::int16_t(code_size) < 2 || std::int16_t(code_size) > 8) return 7;
  const std::uint16_t clear = std::uint16_t(1u << (code_size & 31));
  std::uint16_t bits = std::uint16_t(code_size + 1);
  std::uint32_t limit = 1u << (bits & 31);
  std::uint16_t prev = 0xffff, first = 0xffff;
  const std::uint32_t pixels = m.r32(info + 0x10);
  const std::uint16_t initial_bits = bits, free_code = std::uint16_t(clear + 2);
  std::uint16_t next = free_code;
  std::uint32_t y = 0, pass = 0;
  std::uint16_t pos = 8;  // bits used of the current byte
  std::uint32_t p = f, end = f;
  std::uint16_t x = 0;
  // A byte further on, reading the next block when the buffer is used up; false: a short block.
  auto advance = [&]() {
    ++p;
    if (p < end) return true;
    const std::uint16_t n = std::uint16_t(fb.call(0x9a950, {}));
    if (n < 1) return false;
    const std::uint32_t got = fb.call(0x9a9ce, {f, n});
    p = f;
    end = f + got;
    return end >= f + n;
  };
  for (;;) {
    if (pos == 8) {
      if (!advance()) return 3;
      pos = 0;
    }
    std::uint16_t total = std::uint16_t(bits + pos);
    std::uint32_t code = m.r8(p);
    if (total <= 8) {
      m.w8(p, std::uint8_t(m.r8(p) >> (bits & 31)));
      pos = total;
    } else {
      if (!advance()) return 3;
      code |= std::uint32_t(m.r8(p)) << ((8 - pos) & 31);
      if (total <= 0x10) {
        total = std::uint16_t(total - 8);
        m.w8(p, std::uint8_t(m.r8(p) >> (total & 31)));
        pos = total;
      } else {
        if (!advance()) return 3;
        code |= std::uint32_t(m.r8(p)) << ((0x10 - pos) & 31);
        total = std::uint16_t(total - 0x10);
        m.w8(p, std::uint8_t(m.r8(p) >> (total & 31)));
        pos = total;
      }
    }
    std::uint16_t c = std::uint16_t(code & m.r16(m.g(0x16cc04) + 2 * bits));
    if (c == clear + 1) return 0;  // end code
    if (c > next) return 4;
    if (c == clear) {
      next = free_code;
      bits = initial_bits;
      limit = 1u << (bits & 31);
      prev = 0xffff;
      first = 0xffff;
      continue;
    }
    std::uint32_t sp = stack;
    std::uint16_t walk = c;
    if (c == next) {
      if (prev == 0xffff) return 5;
      m.w8(stack, std::uint8_t(first));
      sp = stack + 1;
      walk = prev;
    }
    while (walk >= clear) {
      m.w8(sp, m.r8(suffix + walk));
      walk = m.r16(prefix + 2u * walk);
      ++sp;
    }
    first = walk;
    std::uint8_t out = std::uint8_t(walk);
    for (;;) {  // 0xbf153: a pixel into the line; a full line into the picture
      m.w8(line + x, out);
      ++x;
      const std::int32_t width = std::int16_t(m.r16(info));
      if (!(std::int32_t(x) < width)) {
        const std::int32_t height = std::int32_t(m.r32(info)) >> 16;
        if (std::int32_t(y & 0xffff) < height) {
          const std::uint32_t dst = pixels + (y & 0xffff) * std::uint32_t(width);
          for (std::int32_t k = 0; k < width; ++k) m.w8(dst + std::uint32_t(k), m.r8(line + std::uint32_t(k)));
        }
        x = 0;
        if (m.r8(info + 6) & 0x40) {
          y += m.r16(m.g(0x16cc24) + 2 * (pass & 0xffff));
          if (!(std::int32_t(y & 0xffff) < height)) {
            ++pass;
            y = m.r16(m.g(0x16cc2e) + 2 * (pass & 0xffff));
          }
        } else {
          ++y;
        }
      }
      if (sp <= stack) break;
      --sp;
      out = m.r8(sp);
    }
    if (next < 0x1000 && prev != 0xffff) {
      m.w8(suffix + next, std::uint8_t(first));
      m.w16(prefix + 2u * next, prev);
      ++next;
      if (!(next < std::uint16_t(limit)) && bits < 0xc) {
        ++bits;
        limit = 1u << (bits & 31);
      }
    }
    prev = c;  // the masked code (+0x110)
  }
}

}  // namespace

std::uint32_t decode_gif(Mem& m, Fallback& fb, std::uint32_t b, std::uint32_t esp) {
  const std::uint32_t f = esp - 0x10 - 0x1c;
  auto freep = [&](std::uint32_t p) { fb.call(0x9a7bf, {p}); };
  if (fb.call(0x9a9ce, {f, 0xd}) != 0xd) return 1;
  for (std::uint32_t k = 0; k < 3; ++k)
    if (m.r8(f + k) != m.r8(m.g(0x1022a0) + k)) return 1;  // "GIF"
  m.w16(b, m.r16(f + 6));
  m.w16(b + 2, m.r16(f + 8));
  m.w16(b + 4, std::uint16_t((m.r8(f + 0xa) & 7) + 1));
  m.w32(b + 0xc, 0);
  m.w16(b + 8, m.r8(f + 0xb));
  if (m.r8(f + 0xa) & 0x80) {
    const std::uint32_t size = 3u << ((m.r8(f + 0xa) & 7) + 1);
    const std::uint32_t pal = fb.call(0x9a789, {size});
    m.w32(b + 0xc, pal);
    if (fb.call(0x9a9ce, {pal, size}) != size) {
      freep(m.r32(b + 0xc));
      return 2;
    }
  }
  for (;;) {
    const std::uint32_t c = fb.call(0x9a950, {});
    if (c != 0x2c && c != 0x21 && c != 0) return 0;
    if (c == 0x21) {
      skip_extension(m, fb, esp - 0x10 - 0x1c - 4);  // 0xbf2f0
      continue;
    }
    if (c != 0x2c) continue;
    if (fb.call(0x9a9ce, {f + 0x10, 9}) != 9) {
      freep(m.r32(b + 0xc));
      return 2;
    }
    m.w16(b, m.r16(f + 0x14));
    m.w16(b + 2, m.r16(f + 0x16));
    const std::int32_t size = (std::int32_t(m.r32(b)) >> 16) * std::int16_t(m.r16(b));
    const std::uint32_t pix = fb.call(0x9a789, {std::uint32_t(size)});
    m.w32(b + 0x10, pix);
    if (pix == 0) {
      freep(m.r32(b + 0xc));
      return 6;
    }
    const std::uint8_t flags = m.r8(f + 0x18);
    if (flags & 0x80) {
      freep(m.r32(b + 0xc));
      const std::uint32_t n = 3u << ((flags & 7) + 1);
      const std::uint32_t pal = fb.call(0x9a789, {n});
      m.w32(b + 0xc, pal);
      if (fb.call(0x9a9ce, {pal, n}) != 0x2c) {  // compared with the block mark, as the original
        freep(m.r32(b + 0xc));
        freep(m.r32(b + 0x10));
        return 2;
      }
    }
    m.w16(b + 4, std::uint16_t((m.r8(f + 0x18) & 7) + 1));
    const std::uint32_t cs = fb.call(0x9a950, {});
    if (cs == 0xffffffffu) {
      freep(m.r32(b + 0xc));
      freep(m.r32(b + 0x10));
      return 1;
    }
    m.w16(b + 6, m.r8(f + 0x18));
    const std::int32_t r = std::int16_t(decode_lzw(m, fb, std::uint16_t(cs), b, esp - 0x10 - 0x1c - 0xc));  // 0xbedf4
    if (r == 0) continue;
    freep(m.r32(b + 0xc));
    freep(m.r32(b + 0x10));
    return std::uint32_t(r);
  }
}

}  // namespace afu::space
