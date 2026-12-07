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

namespace {

std::uint32_t swap32(std::uint32_t v) {
  return ((v & 0xff000000u) >> 24) + (std::uint32_t(std::int32_t(v & 0xff0000) >> 8)) + ((v & 0xff00) << 8) + ((v & 0xff) << 24);
}
bool same4(Mem& m, std::uint32_t a, std::uint32_t b) {
  for (std::uint32_t k = 0; k < 4; ++k)
    if (m.r8(a + k) != m.r8(b + k)) return false;
  return true;
}

// The chunk loop of 0xbf5e4 / 0xbf6c0: from offset 0xc, chunks skipped (sizes rounded up to even)
// until `id`; returns its size (also left at f+4).
std::uint32_t find_chunk(Mem& m, Fallback& fb, std::uint32_t f, std::uint32_t id) {
  fb.call(0x9aae3, {0xc, 0});  // seek
  for (;;) {
    fb.call(0x9a9ce, {f, 4});
    fb.call(0x9a9ce, {f + 4, 4});
    m.w32(f + 4, swap32(m.r32(f + 4)));
    if (same4(m, f, m.g(id))) return m.r32(f + 4);
    if (m.r8(f + 4) & 1) m.w32(f + 4, m.r32(f + 4) + 1);
    fb.call(0x9aae3, {m.r32(f + 4), 1});
  }
}

// 0xbf4c4: the BMHD (byte-swapped width and height), or 0.
std::uint32_t read_bmhd(Mem& m, Fallback& fb, std::uint32_t esp) {
  const std::uint32_t f = esp - 0xc - 0x10;
  fb.call(0x9aae3, {0, 0});
  fb.call(0x9a9ce, {f, 0xc});
  m.w16(m.g(0x238174), same4(m, f + 8, m.g(0x1022a4)) ? 1 : 0);  // "PBM "
  fb.call(0x9a9ce, {f, 4});
  if (!same4(m, f, m.g(0x1022ac))) return 0;  // "BMHD"
  fb.call(0x9a9ce, {f + 0xc, 4});
  const std::uint32_t size = swap32(m.r32(f + 0xc));
  m.w32(f + 0xc, size);
  const std::uint32_t p = fb.call(0x9a789, {size});
  if (p == 0) return 0;
  fb.call(0x9a9ce, {p, m.r32(f + 0xc)});
  for (std::uint32_t o : {0u, 2u}) {
    const std::uint16_t v = m.r16(p + o);
    m.w16(p + o, std::uint16_t((v << 8) | (v >> 8)));
  }
  return p;
}

// 0xbf888(dst, n): a row of n bytes, packed (ByteRun1) when the BMHD's +0xa says so.
void read_row(Mem& m, Fallback& fb, std::uint32_t dst, std::int16_t n) {
  const std::uint32_t hdr = m.r32(m.g(0x16cbf8));
  if (m.r8(hdr + 0xa) == 0) {
    fb.call(0x9a9ce, {dst, std::uint32_t(std::int32_t(n))});
    return;
  }
  std::int16_t bx = 0;
  do {
    const std::uint8_t c = std::uint8_t(fb.call(0x9a950, {}));
    if ((c & 0x80) == 0) {
      for (std::uint16_t k = std::uint16_t(c + 1); k-- != 0;) m.w8(dst + std::uint32_t(std::int32_t(bx++)), std::uint8_t(fb.call(0x9a950, {})));
    } else if (c != 0x80) {
      const std::uint8_t v = std::uint8_t(fb.call(0x9a950, {}));
      for (std::uint16_t k = std::uint16_t(std::uint8_t(~c) + 2); k-- != 0;) m.w8(dst + std::uint32_t(std::int32_t(bx++)), v);
    }
  } while (bx < n);
}

// 0xbf920(src, dst): a planar row to one byte per pixel.
void planes_to_bytes(Mem& m, std::uint32_t src, std::uint32_t dst) {
  const std::uint32_t hdr = m.r32(m.g(0x16cbf8));
  std::int16_t rowbytes = std::int16_t(std::int16_t(m.r16(hdr)) >> 3);
  if (m.r8(hdr) & 7) ++rowbytes;
  for (std::int16_t x = 0; x < std::int16_t(m.r16(hdr)); ++x) {
    const std::uint32_t out = dst + std::uint32_t(std::int32_t(x));
    m.w8(out, 0);
    const std::int8_t mask = std::int8_t(m.r8(m.g(0x16cbe8) + (x & 7)));
    std::uint32_t row = src;
    for (std::int16_t plane = 0; plane < std::int16_t(std::int8_t(m.r8(hdr + 8))); ++plane) {
      if (std::int32_t(mask) & std::int32_t(std::int8_t(m.r8(row + std::uint32_t(x >> 3)))))
        m.w8(out, std::uint8_t(m.r8(out) | m.r8(m.g(0x16cbf0) + std::uint32_t(plane))));
      row += std::uint32_t(std::int32_t(rowbytes));
    }
  }
}

// 0xbf6c0: the BODY decoded into a new picture (rows of the width rounded up to 8 for 5..8 planes).
std::uint32_t read_body(Mem& m, Fallback& fb, std::uint32_t esp) {
  const std::uint32_t f = esp - 0x10 - 0x14;
  find_chunk(m, fb, f, 0x1022bc);  // "BODY"
  std::uint32_t hdr = m.r32(m.g(0x16cbf8));
  auto bytes = [&] { return (std::int32_t(std::int16_t(m.r16(hdr))) + 7) / 8; };
  const std::int32_t planes = std::int8_t(m.r8(hdr + 8));
  const std::int32_t in_row = m.r8(hdr + 9) == 1 ? bytes() * (planes + 1) : bytes() * planes;
  m.w16(f + 0xc, std::uint16_t(in_row));
  std::int32_t out_row = bytes();
  if (std::int8_t(m.r8(hdr + 8)) <= 4) out_row *= planes;
  else if (std::int8_t(m.r8(hdr + 8)) <= 8) out_row <<= 3;
  const std::int32_t height = std::int16_t(m.r16(hdr + 2));
  const std::uint32_t pic = fb.call(0x9a789, {std::uint32_t(out_row * height)});
  m.w32(f + 8, pic);
  std::uint32_t dst = pic;
  for (std::int16_t y = 0; y < std::int16_t(m.r16(m.r32(m.g(0x16cbf8)) + 2)); ++y) {
    read_row(m, fb, m.g(0x237174), std::int16_t(m.r16(f + 0xc)));  // 0xbf888
    if (m.r16(m.g(0x238174)) != 0) {
      for (std::int32_t k = 0; k < out_row; ++k) m.w8(dst + std::uint32_t(k), m.r8(m.g(0x237174) + std::uint32_t(k)));
    } else {
      planes_to_bytes(m, m.g(0x237174), dst);  // 0xbf920
    }
    dst += std::uint32_t(out_row);
    m.w32(f + 0x10, std::uint32_t(y + 1));
  }
  return m.r32(f + 8);
}

}  // namespace

std::uint32_t decode_lbm(Mem& m, Fallback& fb, std::uint32_t b, std::uint32_t esp) {
  const std::uint32_t hdr = read_bmhd(m, fb, esp - 8);  // 0xbf4c4
  m.w32(m.g(0x16cbf8), hdr);
  if (hdr == 0) return 2;
  m.w16(b, m.r16(hdr));
  m.w16(b + 2, m.r16(hdr + 2));
  m.w16(b + 4, std::uint16_t(std::int16_t(std::int8_t(m.r8(hdr + 8)))));
  m.w16(b + 8, m.r16(hdr + 0xc));
  // 0xbf5e4: the CMAP
  const std::uint32_t f5 = esp - 8 - 0x10 - 8;
  const std::uint32_t size = find_chunk(m, fb, f5, 0x1022b4);  // "CMAP"
  const std::uint32_t pal = fb.call(0x9a789, {size});
  if (pal != 0) fb.call(0x9a9ce, {pal, m.r32(f5 + 4)});
  m.w32(m.g(0x16cc00), pal);
  if (pal == 0) {
    fb.call(0x9a7bf, {m.r32(m.g(0x16cbf8))});
    return 2;
  }
  m.w32(b + 0xc, pal);
  const std::uint32_t pic = read_body(m, fb, esp - 8);  // 0xbf6c0
  m.w32(m.g(0x16cbfc), pic);
  if (pic == 0) {
    fb.call(0x9a7bf, {m.r32(m.g(0x16cbf8))});
    return 2;
  }
  m.w32(b + 0x10, pic);
  fb.call(0x9a7bf, {m.r32(m.g(0x16cbf8))});
  return 0;
}

std::uint32_t decode_pcx(Mem& m, Fallback& fb, std::uint32_t b) {
  const std::uint32_t hdr = m.g(0x2370f4);
  if (fb.call(0x9a9ce, {hdr, 0x80}) != 0x80) return 2;
  if (m.r8(hdr) != 0xa || m.r8(hdr + 1) != 5) return 2;
  m.w16(b + 4, 8);
  if (fb.call(0x9aae3, {0xfffffcffu, 2}) != 0) return 2;  // the palette: 0x301 before the end
  const std::uint32_t pal = fb.call(0x9a789, {0x300});
  m.w32(b + 0xc, pal);
  if (pal == 0) return 6;
  if (fb.call(0x9a950, {}) != 0xc || fb.call(0x9a9ce, {m.r32(b + 0xc), 0x300}) == 0) {
    fb.call(0x9a7bf, {m.r32(b + 0xc)});
    return 2;
  }
  fb.call(0x9aae3, {0x80, 0});
  m.w16(m.g(0x238176), m.r16(m.g(0x237136)));
  m.w16(b, std::uint16_t(m.r16(m.g(0x2370fc)) - m.r16(m.g(0x2370f8)) + 1));
  m.w16(b + 2, std::uint16_t(m.r16(m.g(0x2370fe)) - m.r16(m.g(0x2370fa)) + 1));
  const std::int32_t size = std::int16_t(m.r16(b)) * (std::int32_t(m.r32(b)) >> 16);
  const std::uint32_t pix = fb.call(0x9a789, {std::uint32_t(size)});
  m.w32(b + 0x10, pix);
  if (pix == 0) {
    fb.call(0x9a7bf, {m.r32(b + 0xc)});
    return 6;
  }
  std::uint32_t dst = pix;
  if (std::int16_t(m.r16(b + 2)) <= 0) return 0;
  std::int16_t row = 0;
  do {
    std::int16_t x = 0;  // 0xbfb70
    do {
      const std::uint32_t c = fb.call(0x9a950, {});
      if ((c & 0xc0) == 0xc0) {
        const std::uint8_t v = std::uint8_t(fb.call(0x9a950, {}));
        for (std::uint16_t k = std::uint16_t(c & 0x3f); k-- != 0;) m.w8(dst + std::uint32_t(std::int32_t(x++)), v);
      } else {
        m.w8(dst + std::uint32_t(std::int32_t(x++)), std::uint8_t(c));
      }
    } while (x < std::int16_t(m.r16(m.g(0x238176))));
    dst += std::uint32_t(std::int32_t(std::int16_t(m.r16(b))));
    ++row;
  } while (row < std::int16_t(m.r16(b + 2)));
  return 0;
}

}  // namespace afu::space
