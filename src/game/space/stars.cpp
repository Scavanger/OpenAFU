// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/stars.h"

#include <initializer_list>

#include "afu/space/math3d.h"

namespace afu::space {

namespace {
std::int32_t gi(Mem& m, std::uint32_t original) { return std::int32_t(m.r32(m.g(original))); }
}  // namespace

std::uint32_t game_rand(Mem& m) {  // 0xb1b57
  const std::uint32_t state = m.r32(m.g(0x1687f4)) * 0x41c64e6du + 0x3039u;
  m.w32(m.g(0x1687f4), state);
  return (state >> 16) & 0x7fff;
}
std::uint32_t random_below(Mem& m, std::uint32_t n) {  // 0x281dd
  return ((game_rand(m) & 0xff) * n + 0x80) >> 8;
}

void put_pixel(Mem& m, std::int32_t x, std::int32_t y, std::uint8_t colour) {
  const std::int16_t sx = std::int16_t(x), sy = std::int16_t(y);
  if (sx < std::int16_t(m.r16(m.g(0x159518))) || sx > std::int16_t(m.r16(m.g(0x15951c)))) return;
  if (sy < std::int16_t(m.r16(m.g(0x15951a))) || sy > std::int16_t(m.r16(m.g(0x15951e)))) return;
  m.w8(m.r32(m.g(0x150350) + std::uint32_t(y) * 4) + std::uint32_t(x), colour);
}

void clear_rows(Mem& m, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1, std::uint8_t value) {
  const std::uint32_t pitch = m.r32(m.g(0x105340)), buf = m.r32(m.g(0x10534c));
  std::uint32_t row = buf + std::uint32_t(y0) * pitch + std::uint32_t(x0);
  const std::uint32_t last = buf + std::uint32_t(y1) * pitch + std::uint32_t(x0);
  const std::uint32_t width = std::uint32_t(x1 - x0 + 1);
  for (; row <= last; row += pitch)
    for (std::uint32_t k = 0; k < width; ++k) m.w8(row + k, value);
}

void mark_dirty_rows(Mem& m, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1) {
  const std::int32_t lo = x0 & ~3, hi = (x1 + 4) & ~3;
  std::uint32_t n = std::uint32_t(y1 + 1 - y0);
  std::int32_t y = y0;
  do {
    const std::uint32_t a = m.g(0x151380) + std::uint32_t(y) * 4, b = m.g(0x152380) + std::uint32_t(y) * 4;
    if (lo < std::int32_t(m.r32(a))) m.w32(a, std::uint32_t(lo));
    if (hi > std::int32_t(m.r32(b))) m.w32(b, std::uint32_t(hi));
    ++y;
  } while (--n != 0);
}

void vline(Mem& m, std::uint32_t x, std::uint32_t y0, std::uint32_t y1, std::uint8_t colour) {
  // cx = y1 - y0 + 1 in 16 bits; LOOP counts ECX, whose upper half is y1's.
  std::uint32_t n = (y1 & 0xffff0000u) | ((y1 - y0 + 1) & 0xffffu);
  std::uint32_t p = m.r32(m.g(0x150350) + y0 * 4) + (x & 0xffff);
  const std::uint32_t pitch = m.r32(m.g(0x105340));
  do {
    m.w8(p, colour);
    p += pitch;
  } while (--n != 0);
}

void hline(Mem& m, std::uint32_t y, std::uint32_t x0, std::uint32_t x1, std::uint8_t colour) {
  std::uint32_t p = m.r32(m.g(0x150350) + (y & 0xffff) * 4) + (x0 & 0xffff);
  const std::uint32_t n = std::uint32_t(std::int32_t(std::int16_t(std::uint16_t(x1 - x0))) + 1);
  for (std::uint32_t k = 0; k < (n >> 2) * 4; ++k) m.w8(p++, colour);
  for (std::uint32_t k = 0; k < (n & 3); ++k) m.w8(p++, colour);
}

void draw_star(Mem& m, std::int32_t x, std::int32_t y, std::uint32_t kind) {
  switch (kind) {
    default:
      put_pixel(m, x, y, std::int32_t(game_rand(m)) < 0x1000 ? 0x87 : 0x84);
      break;
    case 1:
      put_pixel(m, x, y, 0x87);
      put_pixel(m, x - 1, y, 0x84);
      put_pixel(m, x + 1, y, 0x84);
      put_pixel(m, x - 2, y, 0x82);
      put_pixel(m, x + 2, y, 0x82);
      put_pixel(m, x, y + 1, 0x82);
      put_pixel(m, x, y - 1, 0x82);
      break;
    case 2: put_pixel(m, x, y, 0xa1); break;
    case 3: put_pixel(m, x, y, 0xa9); break;
    case 4:
      put_pixel(m, x, y, 0x84);
      put_pixel(m, x - 1, y - 1, 0x82);
      put_pixel(m, x + 1, y - 1, 0x82);
      put_pixel(m, x - 1, y + 1, 0x82);
      put_pixel(m, x + 1, y + 1, 0x82);
      break;
    case 5:
      put_pixel(m, x, y, 0x84);
      put_pixel(m, x - 1, y, 0x82);
      put_pixel(m, x + 1, y, 0x82);
      put_pixel(m, x, y + 1, 0x82);
      put_pixel(m, x, y - 1, 0x82);
      break;
    case 6:
      put_pixel(m, x, y, 0x84);
      put_pixel(m, x - 1, y, 0x82);
      put_pixel(m, x + 1, y, 0x82);
      break;
  }
}

void move_stars(Mem& m, std::uint32_t star) {
  const std::uint32_t c = m.r32(m.g(0x211344));
  const std::int32_t a1 = std::int32_t((0u - m.r32(c + 0x10)) & 0x3fff);
  const std::int32_t a2 = std::int32_t(m.r32(c + 0x14) & 0x3fff);
  const std::int32_t a3 = std::int32_t((0u - m.r32(c + 0x18)) & 0x3fff);
  constexpr double kPixels = 0.1171731966;  // 0xfb9d4
  const float xo = float(double(a1) * kPixels), yo = float(double(a2) * kPixels);
  const std::int32_t cx = gi(m, 0x16838c) + (gi(m, 0x16839c) >> 1);
  const std::int32_t cy = gi(m, 0x168390) + (gi(m, 0x1683a0) >> 1);
  const float scale = float(double(gi(m, 0x16839c)) / 320.0);  // 0xfb9dc
  float cs = 0.0f, sn = 0.0f;
  if (a3 != 0) sin_cos(&cs, &sn, a3);
  const float wrap_x = m.rf(m.g(0x167748)), wrap_y = m.rf(m.g(0x16774c));
  for (int i = 0; i < 0x5dc; ++i, star += 0xc) {
    float x = m.rf(star + 4) + xo;
    float y = m.rf(star + 8) + yo;
    if (x >= wrap_x) x = x + -1920.0f;  // 0xfb9e0
    else if (-wrap_x > x) x = x + 1920.0f;  // 0xfb9e4
    if (y >= wrap_y) y = y + -1920.0f;
    else if (-wrap_y > y) y = y + 1920.0f;
    if (a3 != 0) {
      m.wf(star + 4, float(double(x) * double(sn) - double(y) * double(cs)));
      m.wf(star + 8, float(double(x) * double(cs) + double(y) * double(sn)));
    } else {
      m.wf(star + 4, x);
      m.wf(star + 8, y);
    }
    std::int32_t sx = truncate_to_int(m.rf(star + 4));
    std::int32_t sy = truncate_to_int(m.rf(star + 8));
    const bool unit = scale == 1.0f || scale != scale;
    if (unit) {
      sx += cx;
      sy += cy;
    } else {
      sx = truncate_to_int(double(sx) * double(scale) + double(cx));
      sy = truncate_to_int(double(sy) * double(scale) + double(cy));
    }
    if (sx - 4 >= gi(m, 0x16838c) && sx + 4 <= gi(m, 0x168394) && sy - 4 >= gi(m, 0x168390) && sy + 4 <= gi(m, 0x168398))
      draw_star(m, sx, sy, m.r32(star));
  }
}

void angles_of_turn(Mem& m, float* mat, std::uint32_t vectors, std::int32_t* out) {
  float v1[3], v2[3], t1[3], t2[3];
  m.rfv(vectors, v1, 3);
  m.rfv(vectors + 0xc, v2, 3);
  transform(t1, v1, mat);
  transform(t2, v2, mat);
  v2[0] = t2[0];
  v2[1] = 0.0f;
  v2[2] = t2[2];
  out[0] = angle_of(t2[0], t2[2]);
  out[1] = angle_of(-t2[1], length(v2));
  inverse_rotation_matrix(out[0], out[1], 0, mat);
  transform(v1, t1, mat);
  out[2] = angle_of(v1[1], v1[0]);
}

void turn_angles(Mem& m, std::uint32_t pa, std::uint32_t pb, std::uint32_t pc, std::uint32_t matrix) {
  float mat[9];
  m.rfv(matrix, mat, 9);
  std::int32_t a[3];
  angles_of_turn(m, mat, m.g(0x167768), a);
  for (int k = 0; k < 9; ++k) m.wf(matrix + 4 * std::uint32_t(k), mat[k]);
  m.w32(pa, std::uint32_t(a[0]) & 0x3fff);
  m.w32(pb, std::uint32_t(a[1]) & 0x3fff);
  m.w32(pc, std::uint32_t(a[2]) & 0x3fff);
}

void camera_turn(Mem& m, std::uint32_t previous) {
  const std::uint32_t c = m.r32(m.g(0x211344));
  float now[9], before[9], turn[9];
  rotation_matrix(std::int32_t(m.r32(c + 4)), std::int32_t(m.r32(c + 8)), std::int32_t(m.r32(c + 0xc)), now);
  inverse_rotation_matrix(std::int32_t(m.r32(previous + 4)), std::int32_t(m.r32(previous + 8)), std::int32_t(m.r32(previous + 0xc)),
                          before);
  multiply(turn, now, before);
  // 0x85952 works on the matrix in place (in the original's stack frame): a scratch copy here.
  struct Local final : Mem {
    Mem& o;
    float f[9];
    explicit Local(Mem& outer, const float* t) : o(outer) {
      shift = outer.shift;
      for (int k = 0; k < 9; ++k) f[k] = t[k];
    }
    std::uint8_t r8(std::uint32_t a) override {
      if (a - 0xfffff000u < 36) return reinterpret_cast<const std::uint8_t*>(f)[a - 0xfffff000u];
      return o.r8(a);
    }
    void w8(std::uint32_t a, std::uint8_t v) override {
      if (a - 0xfffff000u < 36) reinterpret_cast<std::uint8_t*>(f)[a - 0xfffff000u] = v;
      else o.w8(a, v);
    }
  } local(m, turn);
  turn_angles(local, c + 0x10, c + 0x14, c + 0x18, 0xfffff000u);
}

void update_stars(Mem& m) {
  const std::uint32_t c = m.r32(m.g(0x211344));
  if (m.r32(m.g(0x210e48)) != 0 || c == 0) return;
  camera_turn(m, m.g(0x210e1c));
  move_stars(m, m.r32(m.g(0x210e4c)));
  for (std::uint32_t k = 0; k < 0x2c; k += 4) m.w32(m.g(0x210e1c) + k, m.r32(c + k));
}

}  // namespace afu::space
