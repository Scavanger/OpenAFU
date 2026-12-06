// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/astro/fractal.h"

#include <cmath>
#include <cstdlib>
#include <cstring>

namespace afu::astro {
namespace {

struct Look {
  std::int16_t palette;  // < 8000 kPalettes, 8000 the ranges, above random
  char kind;             // a b c m n s y
  double roughness;
  std::uint16_t ranges[6];  // hue 1, saturation 1, value 1, hue 2, saturation 2, value 2
};
#include "fractal_tables.inc"

constexpr int W = 256, H = 168;

struct Maker {
  PlanetPicture& p;
  std::uint32_t state = 1;           // the C library's rand (0xb1b57)
  std::vector<std::uint8_t> second;  // +0x308
  std::uint8_t* cur = nullptr;       // 0x210808
  float rough = 0;                   // 0x15a4cc
  int scale = 0;                     // 0x2107fc
  int id = 0;                        // +0x10

  void srand(std::uint32_t s) { state = s; }
  int rand() {
    state = state * 0x41c64e6du + 0x3039u;
    return int(state >> 16 & 0x7fff);
  }
  std::uint8_t& at(int x, int y) { return cur[y * 256 + x]; }
  void colour(int k, int r, int g, int b) {  // 0x58d9e
    p.palette[std::size_t(k) * 3] = std::uint8_t(r);
    p.palette[std::size_t(k) * 3 + 1] = std::uint8_t(g);
    p.palette[std::size_t(k) * 3 + 2] = std::uint8_t(b);
  }

  // 0x58de8: the palette
  void palette(const Look& look) {
    srand(std::uint32_t(id));
    if (look.palette < 8000) {
      const std::uint8_t* s = kPalettes[look.palette];
      for (int k = 0; k < 0x80; ++k) colour(k, s[k * 3], s[k * 3 + 1], s[k * 3 + 2]);
      return;
    }
    int h1, s1, v1, h2, s2, v2;
    if (look.palette == 8000) {
      h1 = look.ranges[0]; s1 = look.ranges[1]; v1 = look.ranges[2];
      h2 = look.ranges[3]; s2 = look.ranges[4]; v2 = look.ranges[5];
    } else {
      h1 = rand() & 0xff; s1 = rand() & 0xff; v1 = rand() & 0xff;
      h2 = rand() & 0xff; s2 = rand() & 0xff; v2 = rand() & 0xff;
    }
    if (h1 > 0xf0) h1 = 0xf0;
    if (h2 > 0xf0) h2 = 0xf0;
    if (h2 < h1) h2 += 0xf0;
    if (v1 > v2) std::swap(v1, v2);
    if (v2 < 0x14) v2 = 0x14;
    int r = 0, g = 0, b = 0;
    for (int k = 0; k < 0x80; ++k) {
      int h = h1 + (h2 - h1) * k / 0x7f;
      const int s = s1 + (s2 - s1) * k / 0x7f;
      const int v = v1 + (v2 - v1) * k / 0x7f;
      if (h > 0xf0) h -= 0xf0;
      if (h <= 0x28) { r = 0xff; g = h * 0xff / 0x28; b = 0; }
      else if (h <= 0x50) { r = 0xff - (h - 0x28) * 0xff / 0x28; g = 0xff; b = 0; }
      else if (h <= 0x78) { r = 0; g = 0xff; b = (h - 0x50) * 0xff / 0x28; }
      else if (h <= 0xa0) { r = 0; g = 0xff - (h - 0x78) * 0xff / 0x28; b = 0xff; }
      else if (h <= 0xc8) { r = (h - 0xa0) * 0xff / 0x28; g = 0; b = 0xff; }
      else if (h <= 0xf0) { r = 0xff; g = 0; b = 0xff - (h - 0xc8) * 0xff / 0x28; }
      r += int(std::uint32_t((0xff - s) * (0xff - r)) / 0xffu);
      g += int(std::uint32_t((0xff - s) * (0xff - g)) / 0xffu);
      b += int(std::uint32_t((0xff - s) * (0xff - b)) / 0xffu);
      r = r * v / 0xff;
      g = g * v / 0xff;
      b = b * v / 0xff;
      colour(k, r, g, b);
    }
  }

  // 0x584c4: a new point between two, displaced at random by their distance
  int displace(int ax, int ay, int x, int y, int bx, int by) {
    const std::int32_t r = rand() - 0x3fff;
    std::int32_t d = std::int32_t(std::uint32_t(scale) * std::uint32_t(r));
    d = std::int32_t(std::uint32_t(d) * std::uint32_t(std::abs(ax - bx) + std::abs(ay - by)));
    d >>= 0x12;
    int v = d + ((at(ax, ay) + at(bx, by) + 1) >> 1);
    if (v < 1) v = 1;
    if (v >= 0x100) v = 0xff;
    if (x == W - 1 && y <= W / 2) v = at(0, y);
    else if (x == 0 && y >= W / 2) v = at(W - 1, y);
    at(x, y) = std::uint8_t(v);
    return v;
  }

  // 0x58614: the square's edges' middles and its centre, then its four quarters
  void square(int x1, int y1, int x2, int y2) {
    if (x2 - x1 < 2 && y2 - y1 < 2) return;
    const int mx = (x1 + x2) >> 1, my = (y1 + y2) >> 1;
    int a = at(mx, y1);
    if (!a) a = displace(x1, y1, mx, y1, x2, y1);
    int sum = a;
    a = at(x2, my);
    if (!a) a = displace(x2, y1, x2, my, x2, y2);
    sum += a;
    a = at(mx, y2);
    if (!a) a = displace(x1, y2, mx, y2, x2, y2);
    sum += a;
    a = at(x1, my);
    if (!a) a = displace(x1, y1, x1, my, x1, y2);
    sum += a;
    if (at(mx, my) == 0) {
      if (mx == W - 1 && my <= W / 2) at(mx, my) = at(0, my);
      else if (mx == 0 && my >= W / 2) at(0, my) = at(W - 1, my);
      else at(mx, my) = std::uint8_t((sum + 2) >> 2);
    }
    square(x1, y1, mx, my);
    square(mx, y1, x2, my);
    square(mx, my, x2, y2);
    square(x1, my, mx, y2);
  }

  // 0x588fb: a fractal height map in the current buffer
  void heights() {
    scale = int(rough * 8.0f);
    cur[0] = std::uint8_t((((rand() / 256) * 255) >> 7) + 1);
    cur[0xff00] = std::uint8_t((((rand() / 256) * 255) >> 7) + 1);
    cur[0xff] = cur[0];
    cur[0xffff] = cur[0xff00];
    square(0, 0, W - 1, W - 1);
  }

  void row(int y, int value) { std::memset(cur + y * 256, value & 0xff, W); }  // 0x59967

  // 0x596aa: a round dent of radius r
  void dent(int x, int y, int r) {
    for (int i = -r; i < r; ++i)
      for (int j = -r; j < r; ++j)
        if (j * j + i * i < r * r) cur[((j + y + 100) % H) * 256 + (x + i + 100) % W] -= 0x10;
  }
  // 0x59767: an oval patch pulled towards a height
  void patch(int x, int y, int r, int target) {
    const int r2 = r * r;
    for (int i = -2 * r; i < 2 * r; ++i)
      for (int j = -r; j < r; ++j) {
        const int d = (i * i) / 4 + j * j;
        if (d >= r2) continue;
        std::uint8_t& v = cur[((y + j + 100) % H) * 256 + (x + i + 100) % W];
        int t = v;
        t += ((target - t) * (r2 - d)) / (2 * r2);
        v = std::uint8_t(t);
      }
  }
  // 0x59880: a random walk scratching the surface
  void walk(int x, int y, int n) {
    std::uint32_t ux = std::uint32_t(x), uy = std::uint32_t(y);
    for (std::int16_t k = 0; k < std::int16_t(n); ++k) {
      std::uint8_t& v = cur[(uy & 0xffff) * 256 + (ux & 0xffff)];
      if (v >= 4) v -= 4;
      const int r = rand();
      if (r & 1) ++ux;
      else if (r & 2) --ux;
      if (r & 4) ++uy;
      else if (r & 8) --uy;
      ux = (ux & 0xffff) % std::uint32_t(W);
      uy = (uy & 0xffff) % std::uint32_t(H);
    }
  }
  // 0x59d67: smoothed along the rows (into dst, which may be the current buffer)
  void smooth_rows(std::uint8_t* dst) {
    std::uint8_t* out = dst;
    for (int y = 0; y < H - 1; ++y)
      for (int x = 0; x < W; ++x) {
        int c = x + 2;
        if (c >= W) c -= W;
        int a = at(c, y);
        if (--c < 0) c += W;
        a += at(c, y);
        if (--c < 0) c += W;
        a += at(c, y);
        a += at(c, y);
        *out++ = std::uint8_t(a >> 2);
      }
    cur = dst;
  }
  // 0x59eb5: smoothed over 2 x 2
  void smooth_squares(std::uint8_t* dst) {
    std::uint8_t* out = dst;
    for (int y = 0; y < H - 1; ++y)
      for (int x = 0; x < W; ++x) {
        int c = x;
        int a = at(c, y) + cur[y * 256 + c + 0x100];
        if (++c == W) c -= W;
        a += at(c, y) + cur[y * 256 + c + 0x100];
        *out++ = std::uint8_t(a >> 2);
      }
    cur = dst;
  }
  // bands of rows (0x5a182, 0x5a2ff, 0x5a569): mask 0x7f or 0x3f
  void bands(int mask) {
    int last = rand() & mask;
    const int step = H / 0x18;
    for (int y0 = 0; y0 < H; y0 += step) {
      int next = rand() & mask;
      next = (next + last * 3) >> 2;
      for (int k = 0; k < step; ++k) row(y0 + k, std::int16_t(((step - k) * last + next * k) / step));
      last = next;
    }
  }

  void kind_b() {  // 0x5a182: bands and patches (the smoothing goes to the second buffer and is lost)
    bands(0x7f);
    for (int k = 0; k < 0x28; ++k) {
      int x = rand() & 0x7fff, y = rand() & 0x7fff;
      const int t = rand() & 0x7f, r = rand() & 7;
      x %= W;
      y %= H;
      patch(x, y, r, t);
    }
    smooth_rows(second.data());
  }
  void kind_a() {  // 0x5a2ff
    bands(0x3f);
    std::uint8_t* p0 = cur;
    std::uint8_t* p1 = cur + 0x100;
    const int m = (1 << (std::int16_t(rand()) & 3)) - 1;
    for (std::int16_t y = 0; y < H - 1; ++y)
      for (std::int16_t x = 0; x < W; ++x) {
        const std::int16_t r = std::int16_t(rand());
        if ((r & m) == 0) {
          *p0 = std::uint8_t(*p0 + (r & 0x1f));
          *p1 = std::uint8_t(*p1 + (r & 0x1f));
        }
        ++p0;
        ++p1;
      }
    smooth_squares(second.data());
    const std::int16_t n = std::int16_t(rand() & 0x7f);
    for (std::int16_t k = 0; k < n; ++k) {
      int x = std::int16_t(rand() & 0x7fff), y = std::int16_t(rand() & 0x7fff);
      const int t = rand() & 0x7f, r = rand() & 7;
      y %= H;
      x %= W;
      patch(x, y, r, t);
    }
    smooth_rows(p.map.data());
  }
  void kind_y() {  // 0x5a569
    bands(0x7f);
    for (int k = 0; k < 0xa0; ++k) {
      int x = rand() & 0x7fff, y = rand() & 0x7fff;
      const int n = rand() & 0xf;
      rand();
      y %= H;
      x %= W;
      walk(x, y, n);
    }
    smooth_rows(p.map.data());
  }
  void kind_m() {  // 0x5999a: craters, then light from one side
    cur = p.map.data();
    std::memset(cur, 0xf0, std::size_t(W * H));
    auto craters = [&](int count, int radius_mask, bool modulo8) {
      for (int k = 0; k < count; ++k) {
        int x = std::int16_t(rand() & 0x7fff), y = std::int16_t(rand() & 0x7fff);
        rand();
        const int r = modulo8 ? std::int16_t(rand() % 8) : (rand() & radius_mask);
        x %= W;
        y %= H;
        dent(x, y, r);
      }
    };
    craters(rand() % 0x3c, 0x1f, false);
    rand();
    craters(0x50, 0xf, false);
    rand();
    craters(0x4b0, 0, true);
    std::uint8_t* out = second.data();
    const std::uint8_t* in = cur;
    for (std::int16_t y = 0; y < H; ++y)
      for (std::int16_t x = 0; x < W; ++x) {
        const int v = *in++;
        const int dx = x >= W - 2 ? 2 - W : 2, dy = y >= H - 2 ? 2 - H : 2;
        int d = cur[(y + dy) * 256 + x + dx] - v;
        if (d > 0) d >>= 1;
        int s = d + 0xc0;
        if (s > 0xff) s = 0xff;
        if (s < 0) s = 0;
        *out++ = std::uint8_t(s);
      }
    cur = second.data();
    smooth_squares(p.map.data());
  }
  void halve() {  // 0x59642
    for (int k = 0; k < W * H; ++k) {
      cur[k] >>= 1;
      if (cur[k] == 0) cur[k] = 1;
    }
  }
  void clouds() {  // 0x5a6e9: a second, rougher map mixed in, and a palette of 16 shades x 8 tints
    rough = float(double(rough) * 1.5);
    ++id;
    srand(std::uint32_t(id));
    cur = second.data();
    heights();
    cur = p.map.data();
    const std::array<std::uint8_t, 0x180> was = p.palette;
    for (int k = 0; k < 0x80; ++k) {
      const int t = k & 7, g = k >> 3;
      const std::size_t b = std::size_t(g * 8 + 4) * 3;
      int r = was[b], gr = was[b + 1], bl = was[b + 2];
      r += (0xff - r) * t / 7;
      gr += (0xff - gr) * t / 7;
      bl += (0xff - bl) * t / 7;
      colour(k, r, gr, bl);
    }
    std::uint8_t* out = cur;
    const std::uint8_t* a = p.map.data();
    const std::uint8_t* b = second.data();
    for (int y = 0; y < H; ++y)
      for (int x = 0; x < W; ++x) {
        int u = *a++;
        if ((rand() & 0xf) < (u & 0xf) && u < 0xf0) u += 0x10;
        u = (u >> 4) << 3;
        int v = *b++;
        if ((rand() & 0x1f) < (v & 0x1f) && v < 0xe0) v += 0x20;
        v >>= 5;
        *out = std::uint8_t(u + v);
        if (*out == 0) *out = 1;
        ++out;
      }
  }
};

}  // namespace

void make_planet_picture(PlanetPicture& p, int type, int seed) {
  p.type = type;
  p.seed = seed;
  p.map.assign(0x10000, 0);
  if (p.image.size() != 120 * 120) p.image.assign(120 * 120, 0);
  Maker m{p};
  m.id = (seed & 0xff) + ((seed >> 8) & 0xf) * 0x100 + (type & 0xffff) * 0x1000;
  const Look& look = kLooks[std::size_t((m.id >> 8) & 0xff)];
  m.rough = float(look.roughness * 3.5);
  m.palette(look);
  m.cur = p.map.data();
  char kind = look.kind == 's' ? 'c' : look.kind;  // (the original turns 's' into 'c' the first time)
  if (kind != 'n') m.second.assign(0x10000, 0);
  m.srand(std::uint32_t(m.id));
  switch (kind) {
    case 'm': m.kind_m(); m.halve(); break;
    case 'b': m.kind_b(); break;
    case 'a': m.kind_a(); break;
    case 'y': m.kind_y(); break;
    case 'c': m.heights(); m.clouds(); break;
    case 'n': m.heights(); m.halve(); break;
    default: break;
  }
  for (std::uint8_t& c : p.palette) c = std::uint8_t(c >> 2);
}

void draw_planet_picture(PlanetPicture& p, int outside) {
  if (!p.sphere) {  // 0x5a9ea
    for (int i = -60; i < 0; ++i) {
      for (int j = -60; j < 60; ++j) {
        const double x = double(j) + 0.5, y = double(i) + 0.5;
        std::int16_t& out = p.lon[std::size_t(i + 60)][std::size_t(j + 60)];
        if (x * x + y * y > 3600.0) {
          out = -1;
          continue;
        }
        const double z = std::sqrt(double(3600.0L - (long double)x * x - (long double)y * y));
        const double lon = double((long double)std::atan(x / z) * 180.0L / 3.141592653589793L);
        const int u = int(((long double)lon + 90.0L) * ((long double)W / 360.0L));
        const double q = std::sqrt(double((long double)z * z + (long double)x * x));
        const double lat = double((long double)std::atan(y / q) * 180.0L / 3.141592653589793L);
        const int v = int(((long double)lat + 90.0L) * ((long double)H / 180.0L));
        out = std::int16_t(u);
        p.lat[std::size_t(i + 60)] = std::int16_t(v);
      }
    }
    p.sphere = true;
  }
  if (p.image.size() != 120 * 120) p.image.assign(120 * 120, 0);
  std::uint8_t* out = p.image.data();
  for (int k = 0; k < 120; ++k) {
    const int r = k < 60 ? k : 119 - k;
    const int map_row = k < 60 ? p.lat[std::size_t(k)] : 0xa8 - p.lat[std::size_t(119 - k)];
    for (int j = 0; j < 120; ++j, ++out) {
      const int u = p.lon[std::size_t(r)][std::size_t(j)];
      if (u != -1) *out = p.map[std::size_t((map_row * 256 + ((u + p.turn) & 0xff)) & 0xffff)];
      else if (outside) *out = std::uint8_t(outside);
    }
  }
}

}  // namespace afu::astro
