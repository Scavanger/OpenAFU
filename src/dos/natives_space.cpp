// SPDX-License-Identifier: GPL-3.0-or-later
// The native combat code (afu/space) on the original game's memory, checked against the original by
// the shadow harness function by function.
#include <cstring>

#include "afu/dos/natives_script.h"
#include "afu/space/math3d.h"
#include "afu/space/render3d.h"
#include "afu/space/emit.h"
#include "afu/space/view3d.h"
#include <algorithm>
#include <vector>

namespace afu::dos {

namespace {

double rd_double(NativeCall& c, uint32_t original) {
  const uint64_t v = uint64_t(c.mem.r32(c.at(original))) | uint64_t(c.mem.r32(c.at(original) + 4)) << 32;
  double d;
  std::memcpy(&d, &v, 8);
  return d;
}
float rd_float(NativeCall& c, uint32_t guest) {
  const uint32_t v = c.mem.r32(guest);
  float f;
  std::memcpy(&f, &v, 4);
  return f;
}
int32_t rd_int(NativeCall& c, uint32_t original) { return int32_t(c.mem.r32(c.at(original))); }

space::View3D view_of(NativeCall& c) {
  space::View3D v;
  v.left_slope = rd_double(c, 0x211e6c);
  v.right_slope = rd_double(c, 0x211e64);
  v.top_slope = rd_double(c, 0x211e84);
  v.bottom_slope = rd_double(c, 0x211e8c);
  v.depth_scale = rd_double(c, 0x1024c4);
  v.x_scale = rd_double(c, 0x211e74);
  v.y_scale = rd_double(c, 0x211e7c);
  v.half = rd_double(c, 0x1024cc);
  v.centre_x = rd_int(c, 0x211ecc);
  v.centre_y = rd_int(c, 0x211ec8);
  v.min_x = rd_int(c, 0x211efc);
  v.max_x = rd_int(c, 0x211ee0);
  v.min_y = rd_int(c, 0x211f18);
  v.max_y = rd_int(c, 0x211edc);
  return v;
}

// Float arrays of guest memory, worked on locally. Overlapping arrays share one local copy, so a
// result that overwrites an input as it goes behaves as in the original.
class Floats {
 public:
  Floats(NativeCall& c, std::initializer_list<std::pair<uint32_t, uint32_t>> arrays) : c_(c) {
    for (const auto& [a, n] : arrays) {
      lo_ = std::min(lo_, a);
      hi_ = std::max(hi_, a + 4 * n);
      list_.push_back({a, n});
    }
    if (hi_ - lo_ > 0x10000) {  // far apart: separate copies (they cannot overlap)
      for (auto& e : list_) {
        e.local.resize(e.n);
        for (uint32_t k = 0; k < e.n; ++k) e.local[k] = rd_float(c_, e.a + 4 * k);
      }
      return;
    }
    buf_.resize((hi_ - lo_ + 3) / 4);
    for (uint32_t k = 0; k < buf_.size(); ++k) buf_[k] = rd_float(c_, lo_ + 4 * k);
    joined_ = true;
  }
  float* operator[](int i) {
    auto& e = list_[std::size_t(i)];
    return joined_ ? &buf_[(e.a - lo_) / 4] : e.local.data();
  }
  void store(int i) {
    auto& e = list_[std::size_t(i)];
    const float* f = (*this)[i];
    for (uint32_t k = 0; k < e.n; ++k) {
      uint32_t v;
      std::memcpy(&v, &f[k], 4);
      c_.mem.w32(e.a + 4 * k, v);
    }
  }

 private:
  struct E { uint32_t a, n; std::vector<float> local; };
  NativeCall& c_;
  std::vector<E> list_;
  std::vector<float> buf_;
  uint32_t lo_ = 0xffffffff, hi_ = 0;
  bool joined_ = false;
};

uint32_t bits(float f) {
  uint32_t v;
  std::memcpy(&v, &f, 4);
  return v;
}

}  // namespace

uint64_t native_sin_cos(NativeCall& c) {  // 0xb8004 (a*, b*, angle)
  float a, b;
  space::sin_cos(&a, &b, int32_t(c.arg(2)));
  c.mem.w32(c.arg(0), bits(a));
  c.mem.w32(c.arg(1), bits(b));
  return 0;
}

uint64_t native_distance(NativeCall& c) {  // 0xb81ec (p, q): float in EAX
  Floats f(c, {{c.arg(0), 3}, {c.arg(1), 3}});
  return bits(space::distance(f[0], f[1]));
}

uint64_t native_rotation_matrix(NativeCall& c) {  // 0xb82c0 (a0, a1, a2, m)
  float m[9];
  space::rotation_matrix(int32_t(c.arg(0)), int32_t(c.arg(1)), int32_t(c.arg(2)), m);
  for (int k = 0; k < 9; ++k) c.mem.w32(c.arg(3) + 4 * uint32_t(k), bits(m[k]));
  return 0;
}

uint64_t native_inverse_rotation_matrix(NativeCall& c) {  // 0xb83b8 (a0, a1, a2, m)
  float m[9];
  space::inverse_rotation_matrix(int32_t(c.arg(0)), int32_t(c.arg(1)), int32_t(c.arg(2)), m);
  for (int k = 0; k < 9; ++k) c.mem.w32(c.arg(3) + 4 * uint32_t(k), bits(m[k]));
  return 0;
}

uint64_t native_transform(NativeCall& c) {  // 0xb84b8 (out, v, m)
  Floats f(c, {{c.arg(0), 3}, {c.arg(1), 3}, {c.arg(2), 9}});
  space::transform(f[0], f[1], f[2]);
  f.store(0);
  return 0;
}

uint64_t native_multiply(NativeCall& c) {  // 0xb8510 (out, a, m)
  Floats f(c, {{c.arg(0), 9}, {c.arg(1), 9}, {c.arg(2), 9}});
  space::multiply(f[0], f[1], f[2]);
  f.store(0);
  return 0;
}

uint64_t native_box_in_view(NativeCall& c) {  // 0xc86c0 (centre, half sizes)
  Floats f(c, {{c.arg(0), 3}, {c.arg(1), 3}});
  return uint32_t(space::box_in_view(f[0], f[1], rd_double(c, 0x211e6c), rd_double(c, 0x211e64), rd_double(c, 0x211e84),
                                     rd_double(c, 0x211e8c)));
}

uint64_t native_project_vertex(NativeCall& c) {  // 0xc87b8 (cdecl: vertex)
  const uint32_t a = c.arg(0);
  space::ProjVertex p;
  p.x = rd_float(c, a + 0xc);
  p.y = rd_float(c, a + 0x10);
  p.z = rd_float(c, a + 0x14);
  p.depth = int32_t(c.mem.r32(a + 8));
  const int32_t depth_before = p.depth;
  space::project_vertex(view_of(c), p);
  c.mem.w32(a + 0x18, p.clip);
  c.mem.w32(a + 4, uint32_t(p.sy));
  c.mem.w32(a, uint32_t(p.sx));
  if (p.depth != depth_before) c.mem.w32(a + 8, uint32_t(p.depth));
  return 0;
}

namespace {
// The pipeline state copied in from (and back to) the original's globals for one call.
space::Pipeline3D& pipeline() {
  static space::Pipeline3D p;
  return p;
}
void read_floats(NativeCall& c, uint32_t a, float* f, int n) {
  for (int k = 0; k < n; ++k) f[k] = rd_float(c, a + 4 * uint32_t(k));
}
void write_floats(NativeCall& c, uint32_t a, const float* f, int n) {
  for (int k = 0; k < n; ++k) c.mem.w32(a + 4 * uint32_t(k), bits(f[k]));
}
constexpr uint32_t kMatrix = 0x2132cc, kOrigin = 0x236974, kRoll = 0x211f24, kUsed = 0x211f44, kVerts = 0x2132fc;
void read_vertex(NativeCall& c, uint32_t a, space::ProjVertex& v) {
  v.sx = int32_t(c.mem.r32(a));
  v.sy = int32_t(c.mem.r32(a + 4));
  v.depth = int32_t(c.mem.r32(a + 8));
  v.x = rd_float(c, a + 0xc);
  v.y = rd_float(c, a + 0x10);
  v.z = rd_float(c, a + 0x14);
  v.clip = c.mem.r32(a + 0x18);
}
void write_vertex(NativeCall& c, uint32_t a, const space::ProjVertex& v, const space::ProjVertex& before) {
  const uint32_t w[7] = {uint32_t(v.sx), uint32_t(v.sy), uint32_t(v.depth), bits(v.x), bits(v.y), bits(v.z), v.clip};
  const uint32_t b[7] = {uint32_t(before.sx), uint32_t(before.sy), uint32_t(before.depth), bits(before.x),
                         bits(before.y), bits(before.z), before.clip};
  for (int k = 0; k < 7; ++k)
    if (w[k] != b[k]) c.mem.w32(a + 4 * uint32_t(k), w[k]);
}
}  // namespace

uint64_t native_transform_vertices(NativeCall& c) {  // 0xbb74c (submesh)
  const uint32_t mesh = c.arg(0);
  const int32_t count = int32_t(c.mem.r32(mesh));
  const int32_t n = count < 0 ? -count : count;
  if (n > space::kMaxVertices) return 0;
  space::Pipeline3D& p = pipeline();
  read_floats(c, c.at(kMatrix), p.matrix, 9);
  read_floats(c, c.at(kOrigin), p.origin, 3);
  p.roll = int32_t(c.mem.r32(c.at(kRoll)));
  std::vector<float> model(static_cast<size_t>(n) * 3);
  read_floats(c, c.mem.r32(mesh + 0xc), model.data(), n * 3);
  std::vector<space::ProjVertex> prior(static_cast<size_t>(n));
  for (int i = 0; i < n; ++i) {
    p.used[i] = c.mem.r8(c.at(kUsed) + uint32_t(i));
    if (p.used[i]) read_vertex(c, c.at(kVerts) + 0x1c * uint32_t(i), p.verts[i]);
    prior[size_t(i)] = p.verts[i];
  }
  space::transform_vertices(view_of(c), p, count, model.data());
  if (count < 0) write_floats(c, c.at(kMatrix), p.matrix, 9);
  for (int i = 0; i < n; ++i)
    if (p.used[i]) write_vertex(c, c.at(kVerts) + 0x1c * uint32_t(i), p.verts[i], prior[size_t(i)]);
  return 0;
}

uint64_t native_face_visibility(NativeCall& c) {  // 0xbb938 (submesh)
  const uint32_t mesh = c.arg(0);
  space::Pipeline3D& p = pipeline();
  space::FaceSet f;
  f.vertex_count = int32_t(c.mem.r32(mesh));
  f.count = int32_t(c.mem.r32(mesh + 4));
  f.corners = c.mem.r32(mesh + 8);
  const uint32_t plane_at = c.mem.r32(c.at(0x2369b4));
  if ((f.corners != 2 && f.corners != 3) || f.count < 0 || f.count > space::kMaxVertices) {
    c.mem.w32(c.at(0x2369b4), plane_at);
    return 0;
  }
  const int corners = f.corners == 2 ? 3 : 4;
  const size_t nf = size_t(f.count);
  std::vector<float> normals(nf * 3), plane(nf);
  std::vector<int16_t> faces(nf * size_t(1 + corners));
  read_floats(c, c.mem.r32(c.at(0x2369d4)), normals.data(), int(nf * 3));
  read_floats(c, plane_at, plane.data(), int(nf));
  const uint32_t fa = c.mem.r32(mesh + 0x1c);
  int top = -1;
  for (size_t k = 0; k < faces.size(); ++k) {
    faces[k] = int16_t(c.mem.r16(fa + 2 * uint32_t(k)));
    if (k % size_t(1 + corners)) top = std::max(top, int(faces[k]));
  }
  if (top >= space::kMaxVertices) return 0;  // not handled (would reach past the table)
  bool negative = false;
  for (size_t k = 0; k < faces.size(); ++k)
    if (k % size_t(1 + corners) && faces[k] < 0) negative = true;
  if (negative) return 0;
  f.normals = normals.data();
  f.plane = plane.data();
  f.faces = faces.data();
  read_floats(c, c.at(0x236964), p.eye, 3);
  std::vector<uint8_t> used_before(static_cast<size_t>(top + 1)), vis_before(nf);
  for (int i = 0; i <= top; ++i) used_before[size_t(i)] = p.used[i] = c.mem.r8(c.at(kUsed) + uint32_t(i));
  for (size_t i = 0; i < nf; ++i) vis_before[i] = p.face_vis[i] = c.mem.r8(c.at(0x2355dc) + uint32_t(i));
  const int32_t went = space::face_visibility(p, f);
  for (int i = 0; i <= top; ++i)
    if (p.used[i] != used_before[size_t(i)]) c.mem.w8(c.at(kUsed) + uint32_t(i), p.used[i]);
  for (size_t i = 0; i < nf; ++i)
    if (p.face_vis[i] != vis_before[i]) c.mem.w8(c.at(0x2355dc) + uint32_t(i), p.face_vis[i]);
  c.mem.w32(c.at(0x2369b4), plane_at + 4 * uint32_t(went));
  return 0;
}

uint64_t native_length(NativeCall& c) {  // 0xb8228 (v): float in EAX
  float v[3];
  read_floats(c, c.arg(0), v, 3);
  return bits(space::length(v));
}

uint64_t native_normalize(NativeCall& c) {  // 0xb8250 (v, out)
  Floats f(c, {{c.arg(0), 3}, {c.arg(1), 3}});
  space::normalize(f[0], f[1]);
  f.store(1);
  return 0;
}

uint64_t native_light_level(NativeCall& c) {  // 0xbdbd0 (normal)
  float n[3];
  read_floats(c, c.arg(0), n, 3);
  const int32_t count = int32_t(c.mem.r32(c.at(0x23707c)));
  if (count < 0 || count > 64) return 0x10000;
  std::vector<space::Light> lights(static_cast<size_t>(count));
  for (int i = 0; i < count; ++i) read_floats(c, c.at(0x236f64) + 0x1c * uint32_t(i) + 0x10, lights[size_t(i)].direction, 3);
  return uint32_t(space::light_level(n, lights.data(), count, rd_float(c, c.at(0x237088))));
}

namespace {
class GuestMem final : public space::Mem {
 public:
  explicit GuestMem(NativeCall& c) : c_(c) { shift = c.shift; }
  uint8_t r8(uint32_t a) override { return c_.mem.r8(a); }
  void w8(uint32_t a, uint8_t v) override { c_.mem.w8(a, v); }
  uint16_t r16(uint32_t a) override { return c_.mem.r16(a); }
  uint32_t r32(uint32_t a) override { return c_.mem.r32(a); }
  void w32(uint32_t a, uint32_t v) override { c_.mem.w32(a, v); }

 private:
  NativeCall& c_;
};

// The steps below 0xbbbe8, called in the original (played back in shadow mode).
class GuestEmitHost final : public space::EmitHost {
 public:
  explicit GuestEmitHost(NativeCall& c) : c_(c), frame_(c.esp - 0x94) {}
  uint32_t shade_colour(uint32_t normal, bool negated, const float* nn, uint32_t colour) override {
    if (negated) {
      for (int k = 0; k < 3; ++k) c_.mem.w32(frame_ + 4 * uint32_t(k), bits(nn[k]));
      normal = frame_;
    }
    return c_.call(0xbdac4, {normal, colour});
  }
  uint32_t fog_colour(int32_t fog, uint32_t colour) override { return c_.call(0xc0154, {uint32_t(fog), colour}); }
  uint32_t clip(uint32_t style, int32_t& count) override {
    const uint32_t slot = frame_ + 0xc;
    c_.mem.w32(slot, uint32_t(count));
    const uint32_t list = c_.call(0xc8fb8, {style, slot});
    count = int32_t(c_.mem.r32(slot));
    return list;
  }
  void prepare(uint32_t list, int32_t count) override { c_.call(0xb9bb0, {list, uint32_t(count)}); }
  void draw(bool two_pass, uint32_t list, uint32_t colour, uint32_t style, int32_t count, uint32_t texture) override {
    c_.call(two_pass ? 0xbceb8 : 0xbcd70, {list, colour, style, uint32_t(count), texture});
  }

 private:
  NativeCall& c_;
  uint32_t frame_;
};
}  // namespace

uint64_t native_emit_polygons(NativeCall& c) {  // 0xbbbe8 (submesh)
  GuestMem m(c);
  GuestEmitHost host(c);
  space::emit_polygons(m, host, c.arg(0));
  return 0;
}

}  // namespace afu::dos
