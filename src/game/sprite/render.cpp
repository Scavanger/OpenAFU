// SPDX-License-Identifier: GPL-3.0-or-later
// Ports of the original's sprite drawing; see afu/sprite/render.h.
#include "afu/sprite/render.h"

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
  return p;
}

void draw(Canvas& c, const Picture& p, int x, int y) {
  for (int row = 0; row < p.height; ++row) {
    const int ty = y + row;
    if (ty < 0 || ty >= c.height) continue;
    for (int col = 0; col < p.width; ++col) {
      const int tx = x + col;
      const std::uint8_t v = p.pixels[std::size_t(row) * std::size_t(p.width) + std::size_t(col)];
      if (v != kTransparent && tx >= 0 && tx < c.width) c.pixels[std::size_t(ty) * std::size_t(c.width) + std::size_t(tx)] = v;
    }
  }
}

void draw_scaled(Canvas& c, const Picture& p, int x, int y, int scale) {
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
  const std::vector<int> cols = steps(w, sw0, skip_x, sw, 1);
  const std::vector<int> rows = steps(h, sh0, skip_y, sh, w);
  // 0x32f3b: column by column, top to bottom
  for (int col = 0; col < sw; ++col) {
    for (int row = 0; row < sh; ++row) {
      const std::size_t src = std::size_t(std::uint16_t(cols[std::size_t(col)])) + std::size_t(std::uint16_t(rows[std::size_t(row)]));
      if (src >= p.pixels.size()) continue;
      const std::uint8_t v = p.pixels[src];
      const int tx = x + col, ty = y + row;
      if (v != kTransparent && tx >= 0 && tx < c.width && ty >= 0 && ty < c.height)
        c.pixels[std::size_t(ty) * std::size_t(c.width) + std::size_t(tx)] = v;
    }
  }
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
  if (!secondary || !(flags & spr::kSameBox)) {
    const std::uint32_t data = std::uint32_t(r32(s, secondary ? spr::kMarkFrame : spr::kFrame));
    const Picture* p = pictures.picture(data);
    if (!(flags & spr::kScaled)) {
      if (!p) return false;  // 0x337df (direct drawing), not ported
      draw(c, *p, x, y);
    } else if (r16(s, spr::kFrameH) * r16(s, spr::kFrameW) + 4 > 8) {
      if (p) draw_scaled(c, *p, x, y, r32(s, spr::kScale));
    }
  }
  if (secondary) {
    if (!(flags & spr::kScaled)) return false;  // 0x337df, not ported
    const Picture* p = pictures.picture(std::uint32_t(r32(s, spr::kFrame)));
    const int scale = r32(s, spr::kScale);
    const int sx = (r16(s, spr::kSecW) * scale + 0x80) >> 8, sy = (r16(s, spr::kSecH) * scale + 0x80) >> 8;
    if (p && sx > 2 && sy > 2) draw_scaled(c, *p, r16(s, spr::kSecX) - sx / 2, r16(s, spr::kSecY) - sy, scale);
    flags &= 0x7f;
  }
  return true;
}

}  // namespace afu::sprite
