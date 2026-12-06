// SPDX-License-Identifier: GPL-3.0-or-later
// The native combat code (afu/space) on the original game's memory, checked against the original by
// the shadow harness function by function.
#include <cstring>

#include "afu/dos/natives_script.h"
#include "afu/space/math3d.h"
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

}  // namespace afu::dos
