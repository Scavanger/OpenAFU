// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/math3d.h"

#include <cmath>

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

}  // namespace afu::space
