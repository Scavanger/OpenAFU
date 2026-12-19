// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/away/effects.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace afu::away {
namespace {

void plot(sprite::Canvas& c, int x, int y, std::uint8_t colour) {
  if (x >= 0 && x < c.width && y >= 0 && y < c.height) c.put(x, y, colour);
}

// 0x160cb4: four sets of 4x4 masks, levels 0 (all blank) to 6 (none)
constexpr std::uint16_t kMasks[4][7] = {
    {0xffff, 0xfbef, 0xdf6b, 0x3869, 0x8142, 0x0410, 0x0000},
    {0xffff, 0xfd7f, 0xbf6d, 0xc169, 0x1824, 0x0280, 0x0000},
    {0xffff, 0xfebf, 0xb6fd, 0x9683, 0x2418, 0x0140, 0x0000},
    {0xffff, 0xf7df, 0xd6fb, 0x961c, 0x4281, 0x0820, 0x0000},
};

}  // namespace

void draw_line(sprite::Canvas& c, int x0, int y0, int x1, int y1, std::uint8_t colour) {
  // 0x34e62: the clip box is the whole screen (0x4201e sets 0, 0, width-1, height-1)
  auto inside = [&](int x, int y) { return x >= 0 && x <= c.width - 1 && y >= 0 && y <= c.height - 1; };
  if (!inside(x0, y0) || !inside(x1, y1)) return;
  if (y1 < y0) {
    std::swap(x0, x1);
    std::swap(y0, y1);
  }
  if (y1 == y0) {  // 0x34fcf
    if (x0 > x1) std::swap(x0, x1);
    for (int x = x0; x <= x1; ++x) plot(c, x, y0, colour);
    return;
  }
  if (x0 == x1) {  // 0x34fea
    for (int y = y0; y <= y1; ++y) plot(c, x0, y, colour);
    return;
  }
  int dx = x1 - x0, step = 1;
  if (dx <= 0) {
    dx = -dx;
    step = -1;
  }
  const int dy = y1 - y0;
  int x = x0, y = y0;
  if (dx >= dy) {  // x-major
    int e = 2 * dy - dx;
    for (int n = dx; n >= 0; --n) {
      plot(c, x, y, colour);
      if (e >= 0) {
        ++y;
        e -= 2 * dx;
      }
      x += step;
      e += 2 * dy;
    }
  } else {
    int e = 2 * dx - dy;
    for (int n = dy; n >= 0; --n) {
      plot(c, x, y, colour);
      if (e >= 0) {
        x += step;
        e -= 2 * dy;
      }
      ++y;
      e += 2 * dx;
    }
  }
}

std::vector<sprite::Picture> load_raw_pictures(std::span<const std::uint8_t> f) {
  std::vector<sprite::Picture> out;
  if (f.size() < 2) return out;
  const int count = f[0] | f[1] << 8;
  for (int k = 0; k < count; ++k) {
    const std::size_t at = 2 + 4 * std::size_t(k);
    if (at + 4 > f.size()) break;
    std::uint32_t off;
    std::memcpy(&off, &f[at], 4);
    if (off + 4 > f.size()) break;
    sprite::Picture p;
    p.width = f[off] | f[off + 1] << 8;
    p.height = f[off + 2] | f[off + 3] << 8;
    const std::size_t n = std::size_t(p.width) * std::size_t(p.height);
    if (off + 4 + n > f.size()) break;
    p.pixels.assign(f.begin() + off + 4, f.begin() + off + 4 + std::ptrdiff_t(n));
    out.push_back(std::move(p));
  }
  return out;
}

PhaserBeam make_phaser_beam(int x0, int y0, int x1, int y1) {
  PhaserBeam b;
  b.on = true;
  b.x0 = x0;
  b.y0 = y0;
  b.x1 = x1;
  b.y1 = y1;
  const int xr = std::abs(x1 - x0), yr = std::abs(y1 - y0);
  if (yr < xr) {
    b.off_x = 0;
    b.off_y = 1;
  } else {
    b.off_x = 1;
    b.off_y = 0;
  }
  const int length = xr + yr;
  b.segments = length < 0x79 ? 8 : length < 0xf1 ? 0x10 : length < 0x1e1 ? 0x20 : 0x40;
  for (int k = 0; k <= b.segments; ++k)
    b.points.emplace_back(std::int16_t((x1 - x0) * k / b.segments + x0), std::int16_t(k * (y1 - y0) / b.segments + y0));
  b.stage = -1;
  return b;
}

void draw_phaser_beam(sprite::Canvas& c, const PhaserBeam& b, const std::vector<sprite::Picture>& blast) {
  if (!b.on || b.stage < 0) return;
  const int dash = b.stage % 4, ox = b.off_x, oy = b.off_y;
  const auto& p = b.points;
  const bool wide = dash == 0 || dash == 2;
  if (wide) {
    draw_line(c, b.x0 - ox, b.y0 - oy, b.x1 - ox, b.y1 - oy, 0xa6);
    draw_line(c, b.x0, b.y0, b.x1, b.y1, 0xcd);
    draw_line(c, b.x0 + ox, b.y0 + oy, b.x1 + ox, b.y1 + oy, 0xa6);
  } else {
    draw_line(c, b.x0, b.y0, b.x1, b.y1, 0xcd);
  }
  for (int s = dash; s <= b.segments - 2; s += 4) {
    const auto [ax, ay] = p[std::size_t(s)];
    const auto [bx, by] = p[std::size_t(s + 1)];
    if (wide) draw_line(c, ax - ox, ay - oy, bx - ox, by - oy, 0xa7);
    draw_line(c, ax, ay, bx, by, 0xa5);
    if (wide) draw_line(c, ax + ox, ay + oy, bx + ox, by + oy, 0xa7);
  }
  if (blast.empty()) return;
  const sprite::Picture& pic = blast[std::size_t(int(blast.size()) * b.stage / 16)];
  // 0x32c44(x0, y0, picture, 0x80, -0x38, -0x30): half size, its corner (-0x38, -0x30) scaled
  const int sw = std::int16_t(std::uint32_t(pic.width) * 0x80u / 256u), sh = std::int16_t(std::uint32_t(pic.height) * 0x80u / 256u);
  if (pic.width <= 0 || pic.height <= 0) return;
  const int x = b.x0 + (-0x38 * sw) / pic.width, y = b.y0 + (-0x30 * sh) / pic.height;
  sprite::draw_scaled(c, pic, x, y, 0x80);
}

void dissolve(std::vector<std::uint8_t>& out, const std::vector<std::uint8_t>& picture, int w, int h, int level,
              WatcomRand& rand) {
  out = picture;
  const int n = w * h;
  for (int row0 = 0; row0 < h; row0 += 4)
    for (int col0 = 0; col0 < w; col0 += 4) {
      const std::uint16_t mask = kMasks[(rand() >> 3) & 3][level];
      for (int r = 0; r < 4; ++r)
        for (int k = 0; k < 4; ++k) {
          const int bit = r * 4 + k, at = (col0 + k) + (row0 + r) * w;
          if ((mask >> bit) & 1 && at < n) out[std::size_t(at)] = 0x0d;
        }
    }
}

}  // namespace afu::away
