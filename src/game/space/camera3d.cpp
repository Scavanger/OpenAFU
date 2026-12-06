// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/camera3d.h"

#include <cmath>

#include "afu/space/math3d.h"

namespace afu::space {

namespace {
constexpr double kTurns = 2607.594588;  // 0x40a45f306dd69d30: 0x4000 / 2π
double clamp_unit(double r) {
  if (!(r >= -1.0)) return -1.0;  // (0x101c60 / 0x101c70)
  if (!(1.0 >= r)) return 1.0;
  return r;
}
void store(Mem& m, std::uint32_t a, const float* f, int n) {
  for (int k = 0; k < n; ++k) m.wf(a + 4 * std::uint32_t(k), f[k]);
}
}  // namespace

double runtime_asin(double x) { return std::atan2(x, std::sqrt(1.0 - x * x)); }
double runtime_acos(double x) { return 1.5707963267948966 - runtime_asin(x); }

void basis_from(Mem& m, std::uint32_t dir, std::uint32_t upv, std::uint32_t out) {
  float d[3], u[3], r[9];
  m.rfv(dir, d, 3);
  m.rfv(upv, u, 3);
  const double h = std::sqrt(double(d[1]) * double(d[1]) + double(d[2]) * double(d[2]));
  if (h != 0.0) {
    const double inv = 1.0 / h;
    const double a = double(d[1]) * inv, b = double(d[2]) * inv;
    r[0] = float(h);
    r[1] = 0.0f;
    r[2] = d[0];
    r[3] = float(-double(d[0]) * a);
    r[4] = float(b);
    r[5] = d[1];
    r[6] = float(b * -double(d[0]));
    r[7] = float(-a);
    r[8] = d[2];
  } else {
    r[0] = 0.0f; r[1] = 0.0f; r[2] = d[0];
    r[3] = 0.0f; r[4] = 1.0f; r[5] = 0.0f;
    r[6] = -d[0]; r[7] = 0.0f; r[8] = 0.0f;
  }
  double p = (double(u[1]) * double(r[3]) + double(u[0]) * double(r[0])) + double(u[2]) * double(r[6]);
  double q = (double(u[1]) * double(r[4]) + double(u[0]) * double(r[1])) + double(u[2]) * double(r[7]);
  const double len = std::sqrt(p * p + q * q);
  if (len != 0.0) {
    const double inv = 1.0 / len;
    p = p * inv;
    q = inv * q;
  }
  float o[9];
  o[0] = float(double(r[0]) * q - double(r[1]) * p);
  o[1] = float(double(r[1]) * q + double(r[0]) * p);
  o[3] = float(double(r[3]) * q - double(r[4]) * p);
  o[4] = float(double(r[3]) * p + double(r[4]) * q);
  o[6] = float(double(r[6]) * q - double(r[7]) * p);
  o[7] = float(double(r[6]) * p + double(r[7]) * q);
  o[2] = r[2];
  o[5] = r[5];
  o[8] = r[8];
  store(m, out, o, 9);
}

void look_along(Mem& m, std::uint32_t vec, std::uint32_t out) {
  float v[3];
  m.rfv(vec, v, 3);
  const double inv = 1.0 / std::sqrt((double(v[1]) * double(v[1]) + double(v[0]) * double(v[0])) + double(v[2]) * double(v[2]));
  const float nx = float(double(v[0]) * inv), ny = float(double(v[1]) * inv), nz = float(double(v[2]) * inv);
  const double a = runtime_asin(-double(ny));
  const std::int32_t pitch = truncate_to_int(a * kTurns);  // 0x101c58
  const double c = std::cos(a);
  std::int32_t t1 = 0, t2 = 0;
  if (c != 0.0) {
    t1 = truncate_to_int(runtime_acos(clamp_unit(double(nz) / c)) * kTurns);
    t2 = truncate_to_int(runtime_asin(clamp_unit(double(nx) / c)) * kTurns);
  }
  const std::int32_t yaw = t1 < 0 ? 0x2000 - t2 : (t2 >= 0 ? t1 : -t1);
  float rot[9], up[3] = {0.0f, 1.0f, 0.0f}, up2[3];
  rotation_matrix(yaw, pitch, 0, rot);
  transform(up2, up, rot);
  // b7bf0 on the normalised direction and the turned up vector (kept in the stack frame there).
  const float d[3] = {nx, ny, nz};
  // basis_from works on memory; compute it here directly with the same arithmetic.
  const double h = std::sqrt(double(d[1]) * double(d[1]) + double(d[2]) * double(d[2]));
  float r[9];
  if (h != 0.0) {
    const double ih = 1.0 / h;
    const double aa = double(d[1]) * ih, bb = double(d[2]) * ih;
    r[0] = float(h); r[1] = 0.0f; r[2] = d[0];
    r[3] = float(-double(d[0]) * aa); r[4] = float(bb); r[5] = d[1];
    r[6] = float(bb * -double(d[0])); r[7] = float(-aa); r[8] = d[2];
  } else {
    r[0] = 0.0f; r[1] = 0.0f; r[2] = d[0];
    r[3] = 0.0f; r[4] = 1.0f; r[5] = 0.0f;
    r[6] = -d[0]; r[7] = 0.0f; r[8] = 0.0f;
  }
  double p = (double(up2[1]) * double(r[3]) + double(up2[0]) * double(r[0])) + double(up2[2]) * double(r[6]);
  double q = (double(up2[1]) * double(r[4]) + double(up2[0]) * double(r[1])) + double(up2[2]) * double(r[7]);
  const double len = std::sqrt(p * p + q * q);
  if (len != 0.0) {
    const double il = 1.0 / len;
    p = p * il;
    q = il * q;
  }
  float o[9];
  o[0] = float(double(r[0]) * q - double(r[1]) * p);
  o[1] = float(double(r[1]) * q + double(r[0]) * p);
  o[3] = float(double(r[3]) * q - double(r[4]) * p);
  o[4] = float(double(r[3]) * p + double(r[4]) * q);
  o[6] = float(double(r[6]) * q - double(r[7]) * p);
  o[7] = float(double(r[6]) * p + double(r[7]) * q);
  o[2] = r[2];
  o[5] = r[5];
  o[8] = r[8];
  store(m, out, o, 9);
}

void angles_of(Mem& m, std::uint32_t matrix, std::uint32_t pa, std::uint32_t pb, std::uint32_t pc) {
  float mm[9];
  m.rfv(matrix, mm, 9);
  const double a = runtime_asin(double(mm[5]));
  m.w32(pb, std::uint32_t(truncate_to_int(a * -kTurns)));  // 0x101c68
  const double c = std::cos(a);
  if (c == 0.0) {
    m.w32(pc, 0);
    m.w32(pa, 0);
    return;
  }
  const double inv = 1.0 / c;
  auto angle = [&](float cosine, float sine) {
    const std::int32_t t1 = truncate_to_int(runtime_acos(clamp_unit(double(cosine) * inv)) * kTurns);
    const std::int32_t t2 = truncate_to_int(runtime_asin(clamp_unit(-double(sine) * inv)) * kTurns);
    return t1 < 0 ? 0x2000 - t2 : (t2 >= 0 ? t1 : -t1);
  };
  m.w32(pa, std::uint32_t(-angle(mm[8], mm[2])));
  m.w32(pc, std::uint32_t(-angle(mm[4], mm[3])));
}

void set_camera_angles(Mem& m, std::uint32_t a0, std::uint32_t a1, std::uint32_t a2, bool matrix) {
  m.w32(m.g(0x211f1c), a0 & 0x3fff);
  m.w32(m.g(0x211f28), a1 & 0x3fff);
  m.w32(m.g(0x211f24), a2 & 0x3fff);
  if (matrix) {
    float mat[9];
    inverse_rotation_matrix(std::int32_t(a0), std::int32_t(a1), std::int32_t(a2), mat);
    store(m, m.g(0x211e94), mat, 9);
  }
}

void set_camera_position(Mem& m, std::uint32_t p) {
  m.w32(m.g(0x211f2c), m.r32(p));
  m.wf(m.g(0x211f30), -m.rf(p + 8));
  m.w32(m.g(0x211f34), m.r32(p + 4));
}

}  // namespace afu::space
