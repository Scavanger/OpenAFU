// SPDX-License-Identifier: GPL-3.0-or-later
// Small vector / quaternion / matrix helpers for the enhancement models and cinematics.
// Matrices are column-major 4x4 (as OpenGL and glTF): m[col * 4 + row]; vectors are columns (p' = M p).
#pragma once

#include <algorithm>
#include <cmath>

namespace afu::enhance {

struct Vec3 {
  float x = 0, y = 0, z = 0;
  constexpr Vec3() = default;
  constexpr Vec3(float a, float b, float c) : x(a), y(b), z(c) {}
  Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
  Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
  Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
  Vec3 operator-() const { return {-x, -y, -z}; }
  Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
  float operator[](int i) const { return i == 0 ? x : i == 1 ? y : z; }
};
inline float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(const Vec3& a, const Vec3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float length(const Vec3& v) { return std::sqrt(dot(v, v)); }
inline Vec3 normalized(const Vec3& v) {
  const float l = length(v);
  return l > 1e-20f ? v * (1.0f / l) : Vec3{0, 0, 0};
}
inline Vec3 lerp(const Vec3& a, const Vec3& b, float t) { return a + (b - a) * t; }
inline Vec3 vmin(const Vec3& a, const Vec3& b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
inline Vec3 vmax(const Vec3& a, const Vec3& b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }

// Rotation quaternion (x, y, z, w) as glTF stores it.
struct Quat {
  float x = 0, y = 0, z = 0, w = 1;
  static Quat axis_angle(const Vec3& axis, float radians) {
    const Vec3 a = normalized(axis);
    const float s = std::sin(radians * 0.5f);
    return {a.x * s, a.y * s, a.z * s, std::cos(radians * 0.5f)};
  }
  Quat operator*(const Quat& b) const {
    return {w * b.x + x * b.w + y * b.z - z * b.y, w * b.y - x * b.z + y * b.w + z * b.x,
            w * b.z + x * b.y - y * b.x + z * b.w, w * b.w - x * b.x - y * b.y - z * b.z};
  }
  Vec3 rotate(const Vec3& v) const {
    const Vec3 q{x, y, z};
    const Vec3 t = cross(q, v) * 2.0f;
    return v + t * w + cross(q, t);
  }
};
inline Quat normalized(const Quat& q) {
  const float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
  return l > 1e-20f ? Quat{q.x / l, q.y / l, q.z / l, q.w / l} : Quat{};
}
inline Quat slerp(Quat a, Quat b, float t) {
  float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
  if (d < 0) { b = {-b.x, -b.y, -b.z, -b.w}; d = -d; }
  if (d > 0.9995f)
    return normalized(Quat{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t});
  const float th = std::acos(std::clamp(d, -1.0f, 1.0f)), s = std::sin(th);
  const float wa = std::sin((1 - t) * th) / s, wb = std::sin(t * th) / s;
  return {a.x * wa + b.x * wb, a.y * wa + b.y * wb, a.z * wa + b.z * wb, a.w * wa + b.w * wb};
}
// Yaw (about +Y), pitch (about +X), roll (about +Z), in degrees, applied roll, then pitch, then yaw.
inline Quat from_euler_deg(float yaw, float pitch, float roll) {
  const float k = 3.14159265358979f / 180.0f;
  return Quat::axis_angle({0, 1, 0}, yaw * k) * Quat::axis_angle({1, 0, 0}, pitch * k) * Quat::axis_angle({0, 0, 1}, roll * k);
}

struct Mat4 {
  float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  float& at(int row, int col) { return m[col * 4 + row]; }
  float at(int row, int col) const { return m[col * 4 + row]; }
  Mat4 operator*(const Mat4& b) const {
    Mat4 r;
    for (int c = 0; c < 4; ++c)
      for (int rr = 0; rr < 4; ++rr) {
        float s = 0;
        for (int k = 0; k < 4; ++k) s += at(rr, k) * b.at(k, c);
        r.at(rr, c) = s;
      }
    return r;
  }
  Vec3 point(const Vec3& p) const {
    return {at(0, 0) * p.x + at(0, 1) * p.y + at(0, 2) * p.z + at(0, 3), at(1, 0) * p.x + at(1, 1) * p.y + at(1, 2) * p.z + at(1, 3),
            at(2, 0) * p.x + at(2, 1) * p.y + at(2, 2) * p.z + at(2, 3)};
  }
  Vec3 direction(const Vec3& d) const {
    return {at(0, 0) * d.x + at(0, 1) * d.y + at(0, 2) * d.z, at(1, 0) * d.x + at(1, 1) * d.y + at(1, 2) * d.z,
            at(2, 0) * d.x + at(2, 1) * d.y + at(2, 2) * d.z};
  }
  static Mat4 translation(const Vec3& t) { Mat4 r; r.at(0, 3) = t.x; r.at(1, 3) = t.y; r.at(2, 3) = t.z; return r; }
  static Mat4 scale(const Vec3& s) { Mat4 r; r.at(0, 0) = s.x; r.at(1, 1) = s.y; r.at(2, 2) = s.z; return r; }
  static Mat4 rotation(const Quat& q) {
    Mat4 r;
    const float x = q.x, y = q.y, z = q.z, w = q.w;
    r.at(0, 0) = 1 - 2 * (y * y + z * z); r.at(0, 1) = 2 * (x * y - z * w);     r.at(0, 2) = 2 * (x * z + y * w);
    r.at(1, 0) = 2 * (x * y + z * w);     r.at(1, 1) = 1 - 2 * (x * x + z * z); r.at(1, 2) = 2 * (y * z - x * w);
    r.at(2, 0) = 2 * (x * z - y * w);     r.at(2, 1) = 2 * (y * z + x * w);     r.at(2, 2) = 1 - 2 * (x * x + y * y);
    return r;
  }
  static Mat4 trs(const Vec3& t, const Quat& q, const Vec3& s) { return translation(t) * rotation(q) * scale(s); }
  static Mat4 perspective(float fovy_rad, float aspect, float znear, float zfar) {
    Mat4 r;
    const float f = 1.0f / std::tan(fovy_rad * 0.5f);
    r.at(0, 0) = f / aspect; r.at(1, 1) = f;
    r.at(2, 2) = (zfar + znear) / (znear - zfar); r.at(2, 3) = 2 * zfar * znear / (znear - zfar);
    r.at(3, 2) = -1; r.at(3, 3) = 0;
    return r;
  }
  static Mat4 ortho(float l, float r_, float b, float t, float n, float f) {
    Mat4 r;
    r.at(0, 0) = 2 / (r_ - l); r.at(1, 1) = 2 / (t - b); r.at(2, 2) = -2 / (f - n);
    r.at(0, 3) = -(r_ + l) / (r_ - l); r.at(1, 3) = -(t + b) / (t - b); r.at(2, 3) = -(f + n) / (f - n);
    return r;
  }
  // A camera at eye looking at target (right-handed, -Z forward in view space as OpenGL).
  static Mat4 look_at(const Vec3& eye, const Vec3& target, const Vec3& up) {
    const Vec3 f = normalized(target - eye);
    Vec3 s = normalized(cross(f, up));
    if (length(s) < 1e-6f) s = normalized(cross(f, std::fabs(f.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0}));
    const Vec3 u = cross(s, f);
    Mat4 r;
    r.at(0, 0) = s.x; r.at(0, 1) = s.y; r.at(0, 2) = s.z; r.at(0, 3) = -dot(s, eye);
    r.at(1, 0) = u.x; r.at(1, 1) = u.y; r.at(1, 2) = u.z; r.at(1, 3) = -dot(u, eye);
    r.at(2, 0) = -f.x; r.at(2, 1) = -f.y; r.at(2, 2) = -f.z; r.at(2, 3) = dot(f, eye);
    return r;
  }
};
Mat4 inverse(const Mat4& a);       // general inverse (identity if singular)
Mat4 transpose(const Mat4& a);
// Splits an affine matrix into translation, rotation and scale (glTF node matrices).
void decompose(const Mat4& m, Vec3& t, Quat& q, Vec3& s);

// ---- Coordinate conventions (docs/agent-notes/enhanced-models-asset-contract.md) ----
// glTF / OpenAFU model space: metres, right-handed, +Y up, +Z forward (bow), +X port.
// Original game space (render3d.cpp): x starboard, y down, z forward, about one unit per metre.
// The change between them is a half turn about the forward axis: game = (-x, -y, z).
inline Vec3 gltf_to_game(const Vec3& v) { return {-v.x, -v.y, v.z}; }
inline Vec3 game_to_gltf(const Vec3& v) { return {-v.x, -v.y, v.z}; }

}  // namespace afu::enhance
