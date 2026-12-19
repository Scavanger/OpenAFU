// SPDX-License-Identifier: GPL-3.0-or-later
// Ports of the original's sprite drawing; see afu/sprite/render.h.
#include "afu/sprite/render.h"

#include <algorithm>

#include <cstring>

#include "afu/sprite/player.h"

namespace afu::sprite {

namespace {

constexpr std::uint8_t kTransparent = 0x0d;

std::int16_t r16(std::span<const std::uint8_t> s, std::size_t at) { std::int16_t v; std::memcpy(&v, &s[at], 2); return v; }
std::int32_t r32(std::span<const std::uint8_t> s, std::size_t at) { std::int32_t v; std::memcpy(&v, &s[at], 4); return v; }

// 0x32fb0 / 0x32fcb: the original's stepping between source and destination sizes. Destination
// steps go down by `src` each; whenever the count reaches zero or below, `dst` is added back and the
// source index moves on by `unit`. `skip` steps are run first without output (clipped part).
std::vector<int> steps(int src, int dst, int skip, int count, int unit) {
  std::vector<int> out;
  int index = 0;
  auto run = [&](int n, bool keep) {
    int d = dst;
    for (int k = 0; k < n; ++k) {
      if (keep) out.push_back(index);
      d -= src;
      if (d <= 0) {
        do {
          index += unit;
          d += dst;
        } while (d < 0);
      }
    }
  };
  run(skip, false);
  run(count, true);
  return out;
}

}  // namespace

Picture make_picture(const SpriteImage& image) {
  Picture p;
  p.width = int(image.width);
  p.height = int(image.height);
  p.pixels = image.pixels;  // blank pixels hold the blank index (0x0d in the game's sprites): transparent
  // 0x261bc decodes into a buffer whose blank pixels are 0x0d whatever the picture's own blank index
  // (legaleze.spr's logo uses 237), and 0x36113 copies it with 0x0d as transparent
  if (const std::uint8_t key = image.blank(); key != kTransparent)
    for (std::uint8_t& v : p.pixels)
      if (v == key) v = kTransparent;
  return p;
}

void draw(Canvas& c, const Picture& p, int x, int y) {
  for (int row = 0; row < p.height; ++row) {
    const int ty = y + row;
    if (ty < 0 || ty >= c.height) continue;
    for (int col = 0; col < p.width; ++col) {
      const int tx = x + col;
      const std::uint8_t v = p.pixels[std::size_t(row) * std::size_t(p.width) + std::size_t(col)];
      if (v != kTransparent) c.put(tx, ty, v);
    }
  }
}

static void draw_scaled_at(Canvas& c, const Picture& p, int x, int y, int scale, int x512, int y512) {
  const int w = p.width, h = p.height;
  if (w <= 0 || h <= 0) return;
  // 0x32cfc: sizes on screen (unsigned 32-bit products / 256, kept as 16-bit)
  const int sw0 = std::int16_t(std::uint32_t(w) * std::uint32_t(std::int16_t(scale)) / 256u);
  const int sh0 = std::int16_t(std::uint32_t(h) * std::uint32_t(std::int16_t(scale)) / 256u);
  if (sw0 == 0x7fff || sh0 == 0x7fff) return;
  int sw = sw0, sh = sh0;
  if (x > c.clip_right || sw + x <= c.clip_left) return;
  if (y >= c.clip_bottom || y + sh <= c.clip_top) return;
  int skip_x = 0, skip_y = 0;
  if (x < c.clip_left) {
    skip_x = c.clip_left - x;
    sw -= skip_x;
    x = c.clip_left;
  }
  if (x + sw > c.clip_right) sw = c.clip_right - x + 1;
  if (y < c.clip_top) {
    skip_y = c.clip_top - y;
    sh -= skip_y;
    y = c.clip_top;
  }
  if (y + sh > c.clip_bottom) sh = c.clip_bottom - y;
  // Keep the indexed composite for scripts, transitions and hit testing, but
  // don't bake this reduced copy into the Enhanced actor plane. Later writes
  // (scenery, masks, phasers) retain priority even when colours match.
  const auto plane = c.plane;
  if (c.scaled && scale > 0 && scale < 256 && sw > 0 && sh > 0 &&
      c.scaled->size() < 254 && p.pixels.size() >= std::size_t(w)*h) {
    c.scaled->push_back({p,x512,y512,scale,c.clip_left,c.clip_top,c.clip_right+1,c.clip_bottom});
    c.plane = {};
    c.plane_base += 256;
  }
  const std::vector<int> cols = steps(w, sw0, skip_x, sw, 1);
  const std::vector<int> rows = steps(h, sh0, skip_y, sh, w);
  // 0x32f3b: column by column, top to bottom
  for (int col = 0; col < sw; ++col) {
    for (int row = 0; row < sh; ++row) {
      const std::size_t src = std::size_t(std::uint16_t(cols[std::size_t(col)])) + std::size_t(std::uint16_t(rows[std::size_t(row)]));
      if (src >= p.pixels.size()) continue;
      const std::uint8_t v = p.pixels[src];
      const int tx = x + col, ty = y + row;
      if (v != kTransparent) c.put(tx, ty, v);
    }
  }
  c.plane = plane;
}

void draw_scaled(Canvas& c, const Picture& p, int x, int y, int scale) {
  draw_scaled_at(c,p,x,y,scale,x*512,y*512);
}

bool draw_sprite(Canvas& c, std::span<std::uint8_t> s, PictureSource& pictures, const std::int16_t* box) {
  std::uint8_t& flags = s[spr::kFlags];
  int x, y, w, h;
  if (!(s[spr::kWinFlags2] & 1)) {
    x = r16(s, spr::kX) - r16(s, spr::kShownW) / 2;
    y = r16(s, spr::kY) - r16(s, spr::kShownH);
    w = r16(s, spr::kShownW);
    h = r16(s, spr::kShownH);
  } else {
    if (r32(s, spr::kBuffer) == 0 || !box) return true;
    x = box[0];
    y = box[1];
    w = box[2];
    h = box[3];
  }
  if (w == 0 || h == 0 || !(flags & spr::kVisible) || r32(s, spr::kFrame) == 0) return true;
  if (flags & 0x08) return false;  // 0x329bc, not ported
  const bool secondary = flags & spr::kSecondary;
  // With kSameBox the original draws only the small picture: the marked one is still on the screen
  // from before (it redraws only what changed). This draws every frame whole, so the marked picture
  // goes under the small one each time.
  {
    const std::uint32_t data = std::uint32_t(r32(s, secondary ? spr::kMarkFrame : spr::kFrame));
    const Picture* p = pictures.picture(data);
    if (!(flags & spr::kScaled)) {
      if (p) draw(c, *p, x, y);
      else draw_direct(c, pictures, x, y, w, h, data);
    } else if (r16(s, spr::kFrameH) * r16(s, spr::kFrameW) + 4 > 8) {
      if (p) {
        const int scale = r32(s, spr::kScale);
        if (c.scaled && scale > 0 && scale < 256 && !(s[spr::kWinFlags2] & 1))
          draw_scaled_at(c,*p,x,y,scale,r16(s,spr::kX)*512-p->width*scale,
                         r16(s,spr::kY)*512-p->height*scale*2);
        else draw_scaled(c,*p,x,y,scale);
      }
    }
  }
  if (secondary) {
    if (!(flags & spr::kScaled)) {
      const int sw = r16(s, spr::kSecW), sh = r16(s, spr::kSecH);
      draw_direct(c, pictures, r16(s, spr::kSecX) - sw / 2, r16(s, spr::kSecY) - sh, sw, sh, std::uint32_t(r32(s, spr::kFrame)));
      flags &= 0x7f;
      return true;
    }
    const Picture* p = pictures.picture(std::uint32_t(r32(s, spr::kFrame)));
    const int scale = r32(s, spr::kScale);
    const int sx = (r16(s, spr::kSecW) * scale + 0x80) >> 8, sy = (r16(s, spr::kSecH) * scale + 0x80) >> 8;
    if (p && sx > 2 && sy > 2) {
      const int cx = r16(s,spr::kSecX), cy = r16(s,spr::kSecY);
      draw_scaled_at(c,*p,cx-sx/2,cy-sy,scale,cx*512-p->width*scale,cy*512-p->height*scale*2);
    }
    flags &= 0x7f;
  }
  return true;
}

void draw_direct(Canvas& c, PictureSource& pictures, int x, int y, int w, int h, std::uint32_t data) {
  auto u32 = [&](std::uint32_t p) {
    return std::uint32_t(pictures.byte(p)) | std::uint32_t(pictures.byte(p + 1)) << 8 | std::uint32_t(pictures.byte(p + 2)) << 16 |
           std::uint32_t(pictures.byte(p + 3)) << 24;
  };
  std::uint32_t head = u32(data);
  if ((head >> 16) == 3) {
    data -= u32(data + 4);
    head = u32(data);
  }
  const std::uint32_t kind = head >> 16;
  if (kind != 1 && kind != 2) return;
  const std::uint8_t key = std::uint8_t(head);
  int rows = std::min(y + h, c.height) - y;  // the original limits the rows by the screen height only
  if (rows <= 0 || w <= 0) return;
  std::uint32_t at = data + 4;
  std::uint32_t bits = 0;
  int have = 0;
  int prev = -1;
  int row = y, col = x, left = w;
  auto put = [&](int n, int colour) {
    if (colour == key) { col += n; return; }
    for (int k = 0; k < n; ++k, ++col)
      c.put(col, row, std::uint8_t(colour));
  };
  auto take = [&](int n) { bits <<= n; have -= n; };
  for (;;) {
    while (have <= 0x18) {
      bits |= std::uint32_t(pictures.byte(at++)) << (0x18 - have);
      have += 8;
    }
    int count = 0, colour = 0;
    if (kind == 1) {
      const std::uint32_t top = bits >> 26;
      if (top == 63) { count = w; colour = key; take(7); }
      else if (top == 62) { count = int((bits >> 10) & 0xff) + 1; colour = int((bits >> 18) & 0xff); take(22); }
      else if (top >= 60) { count = int((bits >> 16) & 0xf) + 1; colour = int((bits >> 20) & 0x7f) + 0x80; take(16); }
      else if (top >= 56) { count = int((bits >> 23) & 0x1f) + 1; colour = key; take(9); }
      else if (top >= 48) { count = int((bits >> 21) & 1) + 1; colour = int((bits >> 22) & 0x7f) + 0x80; take(11); }
      else if (top >= 32) {
        count = int((bits >> 25) & 7) + 1;
        const int d = int((bits >> 28) & 3);
        colour = (d & 2) ? std::uint8_t((prev + 1) - d) : std::uint8_t(d + prev + 1);
        take(7);
      } else {
        count = 1;
        const int d = int((bits >> 28) & 7);
        colour = (d & 4) ? std::uint8_t((prev - 1) - (d & 3)) : std::uint8_t(prev + 1 + d);
        take(4);
      }
    } else {
      switch (bits >> 30) {
        case 0: count = int((bits >> 22) & 0xff) + 1; colour = key; take(10); break;
        case 1: count = 1; colour = int((bits >> 22) & 0xff); take(10); break;
        case 2: colour = int((bits >> 22) & 0xff); count = int((bits >> 19) & 7) + 1; take(13); break;
        default: count = int((bits >> 14) & 0xff) + 1; colour = int((bits >> 22) & 0xff); take(18); break;
      }
    }
    prev = colour & 0xff;
    // a run can go on into the next rows
    for (;;) {
      if (count < left) { put(count, prev); left -= count; break; }
      put(left, prev);
      count -= left;
      left = w;
      if (--rows <= 0) return;
      ++row;
      col = x;
      if (count == 0) break;
    }
  }
}

}  // namespace afu::sprite
