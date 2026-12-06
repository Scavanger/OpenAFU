// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/math3d.h"

#include <climits>
#include <cmath>
#include <cstring>

namespace afu::space {

namespace {
const std::int32_t kTable[0x1001] = {
#include "sine_table.inc"
};
constexpr float kScale = 5.960464477539063e-08f;  // 0x101cac: 2^-24
double d(float f) { return double(f); }
}  // namespace

void sin_cos(float* a, float* b, std::int32_t angle) {
  const std::int32_t e = angle & 0x3fff;
  std::int32_t va, vb;
  if (e & 0x1000) {
    if (e & 0x2000) {
      va = -kTable[e - 0x3000];
      vb = kTable[0x4000 - e];
    } else {
      va = kTable[e - 0x1000];
      vb = -kTable[0x2000 - e];
    }
  } else if (e & 0x2000) {
    va = -kTable[0x3000 - e];
    vb = -kTable[e - 0x2000];
  } else {
    va = kTable[0x1000 - e];
    vb = kTable[e];
  }
  *a = float(double(va) * double(kScale));
  *b = float(double(vb) * double(kScale));
}

float distance(const float* p, const float* q) {
  const double d0 = d(q[0]) - d(p[0]), d1 = d(q[1]) - d(p[1]), d2 = d(q[2]) - d(p[2]);
  return float(std::sqrt((d0 * d0 + d1 * d1) + d2 * d2));
}

void rotation_matrix(std::int32_t a0, std::int32_t a1, std::int32_t a2, float* m) {
  float sa, ca;
  sin_cos(&sa, &ca, a0);
  const double c0 = sa, s0 = ca;  // (the first output is kept as "c", as the code stores it)
  sin_cos(&sa, &ca, a1);
  const double c1 = sa, s1 = ca;
  sin_cos(&sa, &ca, a2);
  const double C2 = sa, S2 = ca;
  const double c1c0 = c1 * c0, c1s0 = c1 * s0;
  m[0] = float(s0 * S2 + c1c0 * C2);
  m[1] = float(s1 * C2);
  m[2] = float(c1s0 * C2 - c0 * S2);
  m[3] = float(c1c0 * S2 - s0 * C2);
  m[4] = float(s1 * S2);
  m[5] = float(C2 * c0 + c1s0 * S2);
  m[6] = float(s1 * c0);
  m[7] = float(-c1);
  m[8] = float(s1 * s0);
}

void inverse_rotation_matrix(std::int32_t a0, std::int32_t a1, std::int32_t a2, float* m) {
  float sa, ca;
  sin_cos(&sa, &ca, -a0);
  const double c0 = sa, s0 = ca;
  sin_cos(&sa, &ca, -a1);
  const double c1 = sa, s1 = ca;
  sin_cos(&sa, &ca, -a2);
  const double C2 = sa, S2 = ca;
  const double c1c0 = c1 * c0, c1s0 = c1 * s0;
  m[0] = float(s0 * S2 - c1c0 * C2);
  m[1] = float(s0 * C2 + c1c0 * S2);
  m[2] = float(-(s1 * c0));
  m[3] = float(-(s1 * C2));
  m[4] = float(s1 * S2);
  m[5] = float(c1);
  m[6] = float(c0 * S2 + c1s0 * C2);
  m[7] = float(C2 * c0 - c1s0 * S2);
  m[8] = float(s1 * s0);
}

void transform(float* out, const float* v, const float* m) {
  out[0] = float((d(v[1]) * d(m[3]) + d(v[0]) * d(m[0])) + d(v[2]) * d(m[6]));
  out[1] = float((d(v[1]) * d(m[4]) + d(v[0]) * d(m[1])) + d(v[2]) * d(m[7]));
  out[2] = float((d(v[1]) * d(m[5]) + d(v[0]) * d(m[2])) + d(v[2]) * d(m[8]));
}

void multiply(float* out, const float* a, const float* m) {
  for (int r = 0; r < 3; ++r) {
    const float* row = a + 3 * r;
    float* o = out + 3 * r;
    o[0] = float((d(row[1]) * d(m[3]) + d(row[0]) * d(m[0])) + d(row[2]) * d(m[6]));
    o[1] = float((d(row[1]) * d(m[4]) + d(row[0]) * d(m[1])) + d(row[2]) * d(m[7]));
    o[2] = float((d(row[1]) * d(m[5]) + d(row[0]) * d(m[2])) + d(row[2]) * d(m[8]));
  }
}

float length(const float* v) {
  return float(std::sqrt((d(v[1]) * d(v[1]) + d(v[0]) * d(v[0])) + d(v[2]) * d(v[2])));
}

void normalize(const float* v, float* out) {
  const double len = std::sqrt((d(v[1]) * d(v[1]) + d(v[0]) * d(v[0])) + d(v[2]) * d(v[2]));
  if (len == 0.0) {
    out[0] = v[0];
    out[1] = v[1];
    out[2] = v[2];
    return;
  }
  const double inv = 1.0 / len;
  out[0] = float(d(v[0]) * inv);
  out[1] = float(d(v[1]) * inv);
  out[2] = float(d(v[2]) * inv);
}

std::int32_t truncate_to_int(double x) {
  const double t = std::trunc(x);
  if (!(t >= -2147483648.0 && t <= 2147483647.0)) return INT32_MIN;
  return std::int32_t(t);
}

std::int32_t light_level(const float* normal, const Light* lights, std::int32_t count, float ambient) {
  if (count == 0) return 0x10000;
  float sum = ambient;
  for (std::int32_t i = 0; i < count; ++i) {
    const float* l = lights[i].direction;
    const float dot = float((d(l[1]) * d(normal[1]) + d(l[0]) * d(normal[0])) + d(l[2]) * d(normal[2]));
    std::int32_t b;
    std::memcpy(&b, &dot, 4);
    if (b > 0) sum = float(d(sum) + d(dot));
  }
  const std::int32_t v = truncate_to_int(d(sum) * 65536.0);  // 0x10228c
  return v > 0x20000 ? 0x20000 : v;
}

std::int32_t angle_first_octants(float a, float b) {
  if (!(a >= b)) {
    const std::int32_t t = truncate_to_int(double(a) * 16384.0 / double(b));  // 0x101ca8
    const std::int32_t q = std::int32_t(std::int64_t(std::int32_t(std::uint32_t(0x4000 - t) * std::uint32_t(t))) / 0xb400);
    return std::int32_t(std::uint32_t(t) + std::uint32_t(q)) >> 3;
  }
  const std::int32_t t = truncate_to_int(double(b) * 16384.0 / double(a));
  const std::int32_t q = std::int32_t(std::int64_t(std::int32_t(std::uint32_t(0x4000 - t) * std::uint32_t(t))) / 0xb400);
  return 0x1000 - (std::int32_t(std::uint32_t(t) + std::uint32_t(q)) >> 3);
}

std::int32_t angle_of(float a, float b) {
  std::uint32_t ba, bb;
  std::memcpy(&ba, &a, 4);
  std::memcpy(&bb, &b, 4);
  if ((ba & 0x7fffffff) == 0) return 0.0 > double(b) ? 0x2000 : 0;
  if ((bb & 0x7fffffff) == 0) return 0.0 > double(a) ? 0x3000 : 0x1000;
  const bool na = 0.0 > double(a), nb = 0.0 > double(b);
  if (na) a = -a;
  if (nb) b = -b;
  const std::int32_t r = angle_first_octants(a, b);
  if (r == 0) return nb ? 0x2000 : 0;
  if (na) return nb ? r + 0x2000 : 0x4000 - r;
  return nb ? 0x2000 - r : r;
}

void vector_along(float* out, float len, std::int32_t a0, std::int32_t a1) {
  float A0, B0, A1, B1;
  sin_cos(&A0, &B0, a0);
  sin_cos(&A1, &B1, a1);
  const double d = len;
  out[2] = float(double(A1) * d);
  const double db = d * double(B1);
  out[0] = float(double(A0) * db);
  out[1] = float(db * double(B0));
}

int box_in_view(const float* c, const float* h, double left, double right, double top, double bottom) {
  const double z = d(c[2]) + std::fabs(d(h[2]));
  if (1.0 > z) return 0;
  const double hx = std::fabs(d(h[0])), x = d(c[0]);
  if (z * left > x + hx) return 0;
  if (!(z * right >= x - hx)) return 0;
  const double hy = std::fabs(d(h[1])), y = d(c[1]);
  if (z * top > y + hy) return 0;
  if (!(z * bottom >= y - hy)) return 0;
  return 1;
}

int plane_side(const float* n, const float* p) {
  const double d = (double(n[1]) * double(p[1]) + double(n[0]) * double(p[0])) + double(n[2]) * double(p[2]);
  if (0.0 > d) return -1;
  std::uint64_t b;
  std::memcpy(&b, &d, 8);
  return (b & 0x7fffffffffffffffull) != 0 ? 1 : 0;
}

}  // namespace afu::space
