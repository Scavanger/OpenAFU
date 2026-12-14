// SPDX-License-Identifier: GPL-3.0-or-later
// The native combat code (afu/space) on the original game's memory, checked against the original by
// the shadow harness function by function.
#include <cstring>

#include "afu/dos/natives_script.h"
#include "afu/space/math3d.h"
#include "afu/space/camera.h"
#include "afu/space/camera3d.h"
#include "afu/space/clip.h"
#include "afu/space/emit.h"
#include "afu/space/flight.h"
#include "afu/space/engineering.h"
#include "afu/space/fx.h"
#include "afu/space/ai.h"
#include "afu/space/weapons.h"
#include "afu/space/damage.h"
#include "afu/space/sensors.h"
#include "afu/space/gfx.h"
#include "afu/space/help.h"
#include "afu/space/menu.h"
#include "afu/space/lists.h"
#include "afu/space/models.h"
#include "afu/space/release.h"
#include "afu/space/levels.h"
#include "afu/space/tactics.h"
#include "afu/space/decode.h"
#include "afu/space/setup.h"
#include "afu/space/widgets.h"
#include "afu/space/viewport.h"
#include "afu/space/sound.h"
#include "afu/space/ui.h"
#include "afu/space/panels.h"
#include "afu/space/scanner.h"
#include "afu/space/space_loop.h"
#include "afu/space/submesh_program.h"
#include "afu/space/pipeline.h"
#include "afu/space/raster.h"
#include "afu/space/stars.h"
#include "afu/space/render3d.h"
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
void read_floats(NativeCall& c, uint32_t a, float* f, int n) {
  for (int k = 0; k < n; ++k) f[k] = rd_float(c, a + 4 * uint32_t(k));
}
}  // namespace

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
  uint32_t live32(uint32_t a) override { return c_.read_live32(a); }

 private:
  NativeCall& c_;
};

// The steps below 0xbbbe8, called in the original (played back in shadow mode).
class GuestEmitHost final : public space::RenderHost {
 public:
  // emit_esp: ESP at the entry of 0xbbbe8 in the original (its frame lies 0x94 below).
  GuestEmitHost(NativeCall& c, uint32_t emit_esp) : c_(c), frame_(emit_esp - 0x94) {}
  void order_submeshes(uint32_t program) override {
    GuestMem m(c_);
    space::run_submesh_program(m, program, true);  // 0xc7d84
  }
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
  GuestEmitHost host(c, c.esp);
  space::emit_polygons(m, host, c.arg(0));
  return 0;
}

uint64_t native_transform_vertices(NativeCall& c) {  // 0xbb74c (submesh)
  GuestMem m(c);
  space::transform_vertices(m, c.arg(0));
  return 0;
}

uint64_t native_transform_all_vertices(NativeCall& c) {  // 0xbb6c8 (submesh)
  GuestMem m(c);
  space::transform_all_vertices(m, c.arg(0));
  return 0;
}

uint64_t native_face_visibility(NativeCall& c) {  // 0xbb938 (submesh)
  GuestMem m(c);
  space::face_visibility(m, c.arg(0));
  return 0;
}

uint64_t native_lights_for_object(NativeCall& c) {  // 0xbd9d4 (object)
  GuestMem m(c);
  space::lights_for_object(m, c.arg(0));
  return 0;
}

// 0xbb7ec (list, flags): it calls 0xbbbe8 with ESP 0x18 lower than its own entry ESP.
uint64_t native_render_submeshes(NativeCall& c) {
  GuestMem m(c);
  GuestEmitHost host(c, c.esp - 0x18);
  space::render_submeshes(m, host, c.arg(0), c.arg(1));
  return 0;
}

// 0xbb504 (object): it calls 0xbb7ec with ESP 0x2c lower.
uint64_t native_render_object(NativeCall& c) {
  GuestMem m(c);
  GuestEmitHost host(c, c.esp - 0x2c - 0x18);
  space::render_object(m, host, c.arg(0));
  return 0;
}

uint64_t native_shade_colour(NativeCall& c) {  // 0xbdac4 (normal, colour)
  GuestMem m(c);
  float n[3];
  m.rfv(c.arg(0), n, 3);
  return space::shade_colour(m, n, c.arg(1));
}

uint64_t native_fog_colour(NativeCall& c) {  // 0xc0154 (fog, colour)
  GuestMem m(c);
  return space::fog_colour(m, int32_t(c.arg(0)), c.arg(1));
}

uint64_t native_grow_screen_box(NativeCall& c) {  // 0xb9bb0 (list, count)
  GuestMem m(c);
  space::grow_screen_box(m, c.arg(0), int32_t(c.arg(1)));
  return 0;
}

uint64_t native_clip_polygon(NativeCall& c) {  // 0xc8fb8 (style, &count): the clipped list or 0
  GuestMem m(c);
  int32_t n = int32_t(c.mem.r32(c.arg(1)));
  const uint32_t list = space::clip_polygon(m, c.arg(0), n);
  if (list) c.mem.w32(c.arg(1), uint32_t(n));
  return list;
}

namespace {
class GuestRasterHost final : public space::RasterHost {
 public:
  explicit GuestRasterHost(NativeCall& c) : c_(c) {}
  void spans(bool two_pass, int32_t rows) override {
    GuestMem m(c_);
    if (two_pass) space::fill_triangle_no_depth(m, *this, rows);  // 0xbe0ac
    else space::fill_triangle(m, *this, rows);                     // 0xbde24
  }
  void filler(uint32_t original) override { c_.call(original, {}); }

 private:
  NativeCall& c_;
};
uint64_t draw_polygon(NativeCall& c, bool two_pass) {
  GuestMem m(c);
  GuestRasterHost host(c);
  space::draw_polygon(m, host, two_pass, c.arg(0), c.arg(1), c.arg(2), int32_t(c.arg(3)), int32_t(c.arg(4)));
  return 0;
}
}  // namespace

uint64_t native_draw_polygon(NativeCall& c) { return draw_polygon(c, false); }    // 0xbcd70
uint64_t native_draw_polygon_2(NativeCall& c) { return draw_polygon(c, true); }   // 0xbceb8
uint64_t native_begin_frame(NativeCall& c) {                                      // 0xbcd34
  GuestMem m(c);
  space::begin_frame(m);
  return 0;
}

uint64_t native_submesh_program(NativeCall& c) {  // 0xc7d84 (record, restore)
  GuestMem m(c);
  space::run_submesh_program(m, c.arg(0), c.arg(1) != 0);
  return 0;
}

uint64_t native_fill_triangle_no_depth(NativeCall& c) {  // 0xbe0ac (rows)
  GuestMem m(c);
  GuestRasterHost host(c);
  space::fill_triangle_no_depth(m, host, int32_t(c.arg(0)));
  return 0;
}

uint64_t native_fill_triangle(NativeCall& c) {  // 0xbde24 (rows)
  GuestMem m(c);
  GuestRasterHost host(c);
  space::fill_triangle(m, host, int32_t(c.arg(0)));
  return 0;
}

namespace {
class GuestFallback final : public space::Fallback {
 public:
  explicit GuestFallback(NativeCall& c) : c_(c) {}
  uint32_t call(uint32_t original, std::initializer_list<uint32_t> args) override { return c_.call(original, std::vector<uint32_t>(args)); }

 private:
  NativeCall& c_;
};
}  // namespace

// 0xbb504 with every native step joined (ObjectChain): only the steps not native yet are the original's.
uint64_t native_render_object_chain(NativeCall& c) {
  GuestMem m(c);
  GuestFallback fallback(c);
  space::NativePipeline pipeline(m, fallback);
  space::render_object(m, pipeline, c.arg(0));
  return 0;
}

uint64_t native_look_along(NativeCall& c) {  // 0xb77d0 (vector, matrix)
  GuestMem m(c);
  space::look_along(m, c.arg(0), c.arg(1));
  return 0;
}
uint64_t native_angles_of(NativeCall& c) {  // 0xb79a8 (matrix, &a, &b, &c)
  GuestMem m(c);
  space::angles_of(m, c.arg(0), c.arg(1), c.arg(2), c.arg(3));
  return 0;
}
uint64_t native_basis_from(NativeCall& c) {  // 0xb7bf0 (direction, up, matrix)
  GuestMem m(c);
  space::basis_from(m, c.arg(0), c.arg(1), c.arg(2));
  return 0;
}
uint64_t native_camera_angles(NativeCall& c) {  // 0xb94d8 (a0, a1, a2)
  GuestMem m(c);
  space::set_camera_angles(m, c.arg(0), c.arg(1), c.arg(2), false);
  return 0;
}
uint64_t native_camera_angles_matrix(NativeCall& c) {  // 0xb96f8 (a0, a1, a2)
  GuestMem m(c);
  space::set_camera_angles(m, c.arg(0), c.arg(1), c.arg(2), true);
  return 0;
}
uint64_t native_camera_position(NativeCall& c) {  // 0xb96b0 (point)
  GuestMem m(c);
  space::set_camera_position(m, c.arg(0));
  return 0;
}

uint64_t native_update_camera(NativeCall& c) {  // 0x8f7cc
  GuestMem m(c);
  GuestFallback fallback(c);
  space::update_camera(m, fallback);
  return 0;
}
uint64_t native_pick_camera_request(NativeCall& c) {  // 0x8f692
  GuestMem m(c);
  space::pick_camera_request(m);
  return 0;
}
uint64_t native_request_camera(NativeCall& c) {  // 0x8f3d6 (object, view)
  GuestMem m(c);
  space::request_camera(m, c.arg(0), int32_t(c.arg(1)));
  return 0;
}
uint64_t native_ship_at_camera(NativeCall& c) {  // 0x8fa44
  GuestMem m(c);
  return space::ship_at_camera(m);
}
uint64_t native_free_camera(NativeCall& c) {  // 0x8fc4d
  GuestMem m(c);
  space::free_camera(m);
  return 0;
}
uint64_t native_camera_behind(NativeCall& c) {  // 0x90c97 (object, view, distance)
  GuestMem m(c);
  space::camera_behind(m, c.arg(0), c.arg(1), rd_float(c, c.esp + 12));
  return 0;
}
uint64_t native_camera_chase(NativeCall& c) {  // 0x8fef1
  GuestMem m(c);
  return space::camera_chase(m);
}
uint64_t native_camera_over_shoulder(NativeCall& c) {  // 0x90eaa
  GuestMem m(c);
  return space::camera_over_shoulder(m);
}

uint64_t native_update_stars(NativeCall& c) {  // 0x85356
  GuestMem m(c);
  space::update_stars(m);
  return 0;
}
uint64_t native_move_stars(NativeCall& c) {  // 0x853ab (stars)
  GuestMem m(c);
  space::move_stars(m, c.arg(0));
  return 0;
}
uint64_t native_camera_turn(NativeCall& c) {  // 0x858a6 (previous camera)
  GuestMem m(c);
  space::camera_turn(m, c.arg(0));
  return 0;
}
uint64_t native_angle_of(NativeCall& c) {  // 0xb80bc (a, b)
  return uint32_t(space::angle_of(rd_float(c, c.esp + 4), rd_float(c, c.esp + 8)));
}
uint64_t native_put_pixel(NativeCall& c) {  // 0x3508c (x, y, colour)
  GuestMem m(c);
  space::put_pixel(m, int32_t(c.arg(0)), int32_t(c.arg(1)), uint8_t(c.arg(2)));
  return 0;
}

uint64_t native_clear_rows(NativeCall& c) {  // 0x14a94 (x0, y0, x1, y1, value)
  GuestMem m(c);
  space::clear_rows(m, int32_t(c.arg(0)), int32_t(c.arg(1)), int32_t(c.arg(2)), int32_t(c.arg(3)), uint8_t(c.arg(4)));
  return 0;
}
uint64_t native_mark_dirty_rows(NativeCall& c) {  // 0x345ba (x0, y0, x1, y1)
  GuestMem m(c);
  space::mark_dirty_rows(m, int32_t(c.arg(0)), int32_t(c.arg(1)), int32_t(c.arg(2)), int32_t(c.arg(3)));
  return 0;
}

uint64_t native_vline(NativeCall& c) {  // 0x350ce (x, y0, y1, colour)
  GuestMem m(c);
  space::vline(m, c.arg(0), c.arg(1), c.arg(2), uint8_t(c.arg(3)));
  return 0;
}
uint64_t native_hline(NativeCall& c) {  // 0x35106 (y, x0, x1, colour)
  GuestMem m(c);
  space::hline(m, c.arg(0), c.arg(1), c.arg(2), uint8_t(c.arg(3)));
  return 0;
}

uint64_t native_engine_speed(NativeCall& c) {  // 0x8dd84 (ship)
  GuestMem m(c);
  space::engine_speed(m, c.arg(0));
  return 0;
}

uint64_t native_push_speed_sample(NativeCall& c) {  // 0x8dbbf (samples, limit, push): AL
  GuestMem m(c);
  return space::push_speed_sample(m, c.arg(0), rd_float(c, c.esp + 8), rd_float(c, c.esp + 12)) ? 1 : 0;
}
uint64_t native_engine_load(NativeCall& c) {  // 0x8dcb5 (ship)
  GuestMem m(c);
  space::engine_load(m, c.arg(0));
  return 0;
}
uint64_t native_apply_turn(NativeCall& c) {  // 0x8e3f7 (object)
  GuestMem m(c);
  space::apply_turn(m, c.arg(0));
  return 0;
}

uint64_t native_move_ship(NativeCall& c) {  // 0x8bc67 (ship, steered)
  GuestMem m(c);
  space::move_ship(m, c.arg(0), uint8_t(c.arg(1)) != 0);
  return 0;
}

uint64_t native_may_collide(NativeCall& c) {  // 0x8e5a1 (ship, other): AL
  GuestMem m(c);
  return space::may_collide(m, c.arg(0), c.arg(1)) ? 1 : 0;
}

uint64_t native_smooth_steering(NativeCall& c) {  // 0x8e045 (state, p0, p1, p2, p3)
  GuestMem m(c);
  const uint32_t p[4] = {c.arg(1), c.arg(2), c.arg(3), c.arg(4)};
  space::smooth_steering(m, c.arg(0), p);
  return 0;
}

uint64_t native_steer_towards(NativeCall& c) {  // 0x8c55b (ship, target, out)
  GuestMem m(c);
  space::steer_towards(m, c.arg(0), c.arg(1), c.arg(2));
  return 0;
}

uint64_t native_ship_motion(NativeCall& c) {  // 0x8b634 (ship)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::ship_motion(m, fallback, c.arg(0), c.esp);
  return 0;
}

uint64_t native_system_power(NativeCall& c) {
  GuestMem m(c);
  space::system_power(m, c.arg(0), c.arg(1));
  return 0;
}
uint64_t native_system_repair(NativeCall& c) {
  GuestMem m(c);
  space::system_repair(m, c.arg(0), c.arg(1));
  return 0;
}
uint64_t native_system_units(NativeCall& c) {
  GuestMem m(c);
  space::system_units(m, c.arg(0), c.arg(1));
  return 0;
}
uint64_t native_system_restore(NativeCall& c) {
  GuestMem m(c);
  space::system_restore(m, c.arg(0), c.arg(1));
  return 0;
}
uint64_t native_gauge_wanted(NativeCall& c) {
  GuestMem m(c);
  space::gauge_wanted(m, c.arg(0), c.arg(1));
  return 0;
}
uint64_t native_gauge_working(NativeCall& c) {
  GuestMem m(c);
  space::gauge_working(m, c.arg(0), c.arg(1));
  return 0;
}
uint64_t native_power_plant(NativeCall& c) {  // 0x72df2 (record)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::power_plant(m, fallback, c.arg(0));
  return 0;
}

uint64_t native_engineering_update(NativeCall& c) {  // 0x727c6 (record)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::engineering_update(m, fallback, c.arg(0), c.esp);
  return 0;
}

uint64_t native_object_effects_on(NativeCall& c) {  // 0x7adc9 (object)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::object_effects_on(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_object_effects_off(NativeCall& c) {  // 0x7acea (object)
  GuestMem m(c);
  space::object_effects_off(m, c.arg(0));
  return 0;
}
uint64_t native_effect_timer(NativeCall& c) {  // 0x7c78b (ship)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::effect_timer(m, fallback, c.arg(0));
  return 0;
}

uint64_t native_ship_tactics(NativeCall& c) {  // 0x77324 (ship)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::ship_tactics(m, fallback, c.arg(0), c.esp);
  return 0;
}

uint64_t native_ship_frame(NativeCall& c) {  // 0x94c83 (ship)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::ship_frame(m, fallback, c.arg(0), c.esp);
  return 0;
}

uint64_t native_shield_effect(NativeCall& c) {  // 0x93831 (ship)
  GuestMem m(c);
  GuestFallback fallback(c);
  // The original's uninitialised local -0x20(%ebp): 0x30 below the stack pointer at entry.
  space::shield_effect(m, fallback, c.arg(0), c.mem.r32(c.esp - 0x30));
  return 0;
}

uint64_t native_phaser_beams(NativeCall& c) {  // 0x87b0c (ship)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::phaser_beams(m, fallback, c.arg(0), c.esp);
  return 0;
}

uint64_t native_destroy_ship(NativeCall& c) {  // 0x7b1c7 (ship)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::destroy_ship(m, fallback, c.arg(0), c.esp - 0x10);  // the original's frame pointer
  return 0;
}

uint64_t native_parts_on_deck(NativeCall& c) {  // 0x749e7 (list, deck)
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::parts_on_deck(m, fallback, c.arg(0), c.arg(1));
}
uint64_t native_pick_part(NativeCall& c) {  // 0x74897 (list)
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::pick_part(m, fallback, c.arg(0));
}
uint64_t native_concussion(NativeCall& c) {  // 0x6e572 (list)
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::concussion(m, fallback, c.arg(0), c.esp - 0x10);
}
uint64_t native_shield_leak(NativeCall& c) {  // 0x6eca1 (kind, strength)
  GuestMem m(c);
  return uint32_t(space::shield_leak(m, c.arg(0), std::int32_t(c.arg(1)), c.esp - 0x10));
}
uint64_t native_ship_condition(NativeCall& c) {  // 0x6ff5f (record)
  GuestMem m(c);
  return uint32_t(space::ship_condition(m, c.arg(0)));
}
uint64_t native_damage_voice(NativeCall& c) {  // 0x6f793 (part)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::damage_voice(m, fallback, c.arg(0));
  return 0;
}

uint64_t native_strongest_shield(NativeCall& c) {  // 0x7821d (record)
  GuestMem m(c);
  GuestFallback fallback(c);
  return uint32_t(space::strongest_shield(m, fallback, c.arg(0)));
}
uint64_t native_weakest_shield(NativeCall& c) {  // 0x78046 (record)
  GuestMem m(c);
  GuestFallback fallback(c);
  return uint32_t(space::weakest_shield(m, fallback, c.arg(0)));
}
uint64_t native_face_strong_shield(NativeCall& c) {  // 0x78137 (ship)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::face_strong_shield(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_flank_weak_shield(NativeCall& c) {  // 0x77ee9 (ship, distance)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::flank_weak_shield(m, fallback, c.arg(0), std::int32_t(c.arg(1)));
  return 0;
}
uint64_t native_sudden_impact(NativeCall& c) {  // 0x7831d (ship)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::sudden_impact(m, fallback, c.arg(0), c.esp);
  return 0;
}
uint64_t native_warp_away(NativeCall& c) {  // 0x77eaf (ship)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::warp_away(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_delegate_script(NativeCall& c) {  // 0x7d55e (script)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::delegate_script(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_alert_off(NativeCall& c) {  // 0x7865d
  GuestMem m(c);
  GuestFallback fallback(c);
  space::alert_off(m, fallback);
  return 0;
}
uint64_t native_alert_on(NativeCall& c) {  // 0x785e7
  GuestMem m(c);
  GuestFallback fallback(c);
  space::alert_on(m, fallback);
  return 0;
}

uint64_t native_choose_target(NativeCall& c) {  // 0x95059 (index)
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::choose_target(m, fallback, c.arg(0));
}
uint64_t native_acquire_target(NativeCall& c) {  // 0x78440 (ship)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::acquire_target(m, fallback, c.arg(0));
  return 0;
}

uint64_t native_can_fire(NativeCall& c) {  // 0x87374 (ship, index)
  GuestMem m(c);
  return space::can_fire(m, c.arg(0), c.arg(1)) ? 1 : 0;
}
uint64_t native_phaser_accuracy(NativeCall& c) {  // 0x88bfa (ship)
  GuestMem m(c);
  return uint32_t(space::phaser_accuracy(m, c.arg(0)));
}
uint64_t native_fire_phasers(NativeCall& c) {  // 0x8743d (ship)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::fire_phasers(m, fallback, c.arg(0), c.esp);
  return 0;
}

uint64_t native_launcher_offset(NativeCall& c) {  // 0x86edf (ship, out, index)
  GuestMem m(c);
  float out[3];
  space::launcher_offset(m, c.arg(0), out, c.arg(2));
  for (int k = 0; k < 3; ++k) m.wf(c.arg(1) + 4 * std::uint32_t(k), out[k]);
  return 0;
}
uint64_t native_torpedo_tube(NativeCall& c) {  // 0x87290 (ship, target)
  GuestMem m(c);
  return space::torpedo_tube(m, c.arg(0), c.arg(1));
}
uint64_t native_fire_torpedoes(NativeCall& c) {  // 0x85e1a (ship, homing, spread)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::fire_torpedoes(m, fallback, c.arg(0), std::uint8_t(c.arg(1)), std::int32_t(c.arg(2)), c.esp);
  return 0;
}

uint64_t native_fight_standing(NativeCall& c) {  // 0x768b7 (ship)
  GuestMem m(c);
  return uint32_t(space::fight_standing(m, c.arg(0)));
}
uint64_t native_ship_event(NativeCall& c) {  // 0x770b2 (ship, event)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::ship_event(m, fallback, c.arg(0), c.arg(1), c.esp);
  return 0;
}
uint64_t native_ship_status(NativeCall& c) {  // 0x76b95 (ship)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::ship_status(m, fallback, c.arg(0), c.esp);
  return 0;
}

uint64_t native_push_camera_request(NativeCall& c) {  // 0x8f45c (object, shot, priority)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::push_camera_request(m, fallback, c.arg(0), std::int32_t(c.arg(1)), std::int32_t(c.arg(2)));
  return 0;
}

uint64_t native_new_anim_texture(NativeCall& c) {  // 0x890c0 (animation, file)
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::new_anim_texture(m, fallback, c.arg(0), c.arg(1));
}
uint64_t native_free_anim_texture(NativeCall& c) {  // 0x8941b (texture)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::free_anim_texture(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_find_material(NativeCall& c) {  // 0x88fa4 (list, name)
  GuestMem m(c);
  return space::find_material(m, c.arg(0), c.arg(1));
}
uint64_t native_attach_anim_texture(NativeCall& c) {  // 0x8927c (object, texture, name)
  GuestMem m(c);
  return space::attach_anim_texture(m, c.arg(0), c.arg(1), c.arg(2)) ? 1 : 0;
}

uint64_t native_hurt_entries(NativeCall& c) {  // 0x7703a (event record)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::hurt_entries(m, fallback, c.arg(0));
  return 0;
}

uint64_t native_core_damage(NativeCall& c) {  // 0x6e650 (record, chance)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::core_damage(m, fallback, c.arg(0), c.arg(1) != 0, c.esp);
  return 0;
}

uint64_t native_clear_script_request(NativeCall& c) {  // 0x76c68
  GuestMem m(c);
  space::clear_script_request(m);
  return 0;
}
uint64_t native_script_effects(NativeCall& c) {  // 0x76ca6
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::script_effects(m, fallback) ? 1 : 0;
}

uint64_t native_wreck_frame(NativeCall& c) {  // 0x7bd96
  GuestMem m(c);
  GuestFallback fallback(c);
  space::wreck_frame(m, fallback, c.esp);
  return 0;
}

uint64_t native_self_destruct_countdown(NativeCall& c) {  // 0x7c834
  GuestMem m(c);
  GuestFallback fallback(c);
  space::self_destruct_countdown(m, fallback, c.esp);
  return 0;
}

uint64_t native_enemy_escaped(NativeCall& c) {  // 0x8512e
  GuestMem m(c);
  GuestFallback fallback(c);
  space::enemy_escaped(m, fallback);
  return 0;
}

uint64_t native_message_log_display(NativeCall& c) {  // 0x92cc3 (class)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::message_log_display(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_relative_angles(NativeCall& c) {  // 0x933cd
  GuestMem m(c);
  space::relative_angles(m, c.arg(0), c.arg(1), c.arg(2), c.arg(3));
  return 0;
}
uint64_t native_facing_system(NativeCall& c) {  // 0x93538
  GuestMem m(c);
  return std::uint32_t(space::facing_system(m, c.arg(0), c.arg(1)));
}
uint64_t native_player_readings(NativeCall& c) {  // 0x91889
  GuestMem m(c);
  space::player_readings(m, c.arg(0), c.arg(1));
  return 0;
}
uint64_t native_enemy_readings(NativeCall& c) {  // 0x91aa7
  GuestMem m(c);
  space::enemy_readings(m, c.arg(0), c.arg(1));
  return 0;
}
uint64_t native_target_display(NativeCall& c) {  // 0x91ebb (mode)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::target_display(m, fallback, c.arg(0), c.esp);
  return 0;
}

uint64_t native_clear_panel_area(NativeCall& c) {  // 0x833f1
  GuestMem m(c);
  space::clear_panel_area(m);
  return 0;
}
uint64_t native_space_start(NativeCall& c) {  // 0x827c4..0x82859
  GuestMem m(c);
  GuestFallback fallback(c);
  space::space_start(m, fallback, c.esp);
  return 0;
}
uint64_t native_space_panel(NativeCall& c) {  // 0x82859..0x82915
  GuestMem m(c);
  GuestFallback fallback(c);
  space::space_panel(m, fallback, c.ebp);
  return 0;
}
uint64_t native_space_leave(NativeCall& c) {  // 0x82c57..
  GuestMem m(c);
  GuestFallback fallback(c);
  space::space_leave(m, fallback, c.ebp);
  return 0;
}
uint64_t native_space_frame(NativeCall& c) {  // 0x82915: a pass of the main loop 0x827c4
  GuestMem m(c);
  GuestFallback fallback(c);
  space::space_frame(m, fallback, c.ebp);
  return 0;
}

uint64_t native_space_input(NativeCall& c) {  // 0x82e27 (button list)
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::space_input(m, fallback, c.arg(0), c.esp);
}

uint64_t native_flight_keys(NativeCall& c) {  // 0x8c86c (steering record)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::flight_keys(m, fallback, c.arg(0), c.esp);
  return 0;
}

uint64_t native_camera_beside(NativeCall& c) {  // 0x9014c
  GuestMem m(c);
  std::uint32_t d = c.arg(2);
  float dist;
  std::memcpy(&dist, &d, 4);
  space::camera_beside(m, c.arg(0), c.arg(1), dist, std::uint8_t(c.arg(3)) != 0);
  return 0;
}
uint64_t native_camera_beside_mode(NativeCall& c, std::uint32_t turn, bool mirror) {
  GuestMem m(c);
  return space::camera_beside_mode(m, turn, mirror);
}
uint64_t native_camera_circle(NativeCall& c, bool behind) {  // 0x90a80 / 0x90b67
  GuestMem m(c);
  return space::camera_circle(m, behind);
}
uint64_t native_turn_camera(NativeCall& c) {  // 0x8fb92
  GuestMem m(c);
  space::turn_camera(m, std::int32_t(c.arg(0)));
  return 0;
}
uint64_t native_redraw_panels(NativeCall& c) {  // 0x826ff
  GuestMem m(c);
  space::redraw_panels(m);
  return 0;
}
uint64_t native_key_binding(NativeCall& c) {  // 0x97f95 (key)
  GuestMem m(c);
  return std::uint32_t(space::key_binding(m, c.arg(0)));
}
uint64_t native_start_evasion(NativeCall& c) {  // 0x7c554 (ship)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::start_evasion(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_sensor_zoom_in(NativeCall& c) {  // 0x8a5df
  GuestMem m(c);
  space::sensor_zoom(m, true);
  return 0;
}
uint64_t native_sensor_zoom_out(NativeCall& c) {  // 0x8a7d2
  GuestMem m(c);
  space::sensor_zoom(m, false);
  return 0;
}
uint64_t native_weapons_lock(NativeCall& c) {  // 0x794f3 (on)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::weapons_lock(m, fallback, std::uint8_t(c.arg(0)) != 0, c.esp);
  return 0;
}
uint64_t native_cloak_step(NativeCall& c) {  // 0x7cb69 (ship, uncloak)
  GuestMem m(c);
  space::cloak_step(m, c.arg(0), std::uint8_t(c.arg(1)) != 0);
  return 0;
}
uint64_t native_gfx_set_colours(NativeCall& c) {  // 0x33d12
  GuestMem m(c);
  space::gfx_set_colours(m, uint8_t(c.arg(0)), uint8_t(c.arg(1)));
  return 0;
}
uint64_t native_gfx_save_state(NativeCall& c) {  // 0x33d84
  GuestMem m(c);
  space::gfx_save_state(m);
  return 0;
}
uint64_t native_gfx_restore_state(NativeCall& c) {  // 0x33db1
  GuestMem m(c);
  space::gfx_restore_state(m);
  return 0;
}
uint64_t native_gfx_set_target(NativeCall& c) {  // 0x33dde
  GuestMem m(c);
  space::gfx_set_target(m, uint16_t(c.arg(0)));
  return 0;
}
uint64_t native_gfx_text(NativeCall& c) {  // 0x33e04
  GuestMem m(c);
  space::gfx_text(m, c.arg(0), c.arg(1), c.arg(2));
  return 0;
}
uint64_t native_draw_sprite(NativeCall& c) {  // 0x329bc
  GuestMem m(c);
  space::draw_sprite(m, c.arg(0), c.arg(1), c.arg(2));
  return 0;
}
uint64_t native_button_picture(NativeCall& c) {  // 0x315c7
  GuestMem m(c);
  space::draw_button_picture(m, c.arg(0));
  return 0;
}
uint64_t native_draw_label(NativeCall& c) {  // 0x318a5
  GuestMem m(c);
  space::draw_label(m, c.arg(0));
  return 0;
}
uint64_t native_draw_label_plain(NativeCall& c) {  // 0x3191d
  GuestMem m(c);
  space::draw_label_plain(m, c.arg(0));
  return 0;
}
uint64_t native_draw_frame(NativeCall& c) {  // 0x317c4
  GuestMem m(c);
  space::draw_frame(m, c.arg(0));
  return 0;
}
uint64_t native_draw_switch_picture(NativeCall& c) {  // 0x313bc
  GuestMem m(c);
  space::draw_switch_picture(m, c.arg(0));
  return 0;
}
uint64_t native_draw_still(NativeCall& c) {  // 0x3136a
  GuestMem m(c);
  space::draw_still(m, c.arg(0));
  return 0;
}
uint64_t native_draw_slider_pictures(NativeCall& c) {  // 0x3174f
  GuestMem m(c);
  space::draw_slider_pictures(m, c.arg(0));
  return 0;
}
uint64_t native_draw_light(NativeCall& c) {  // 0x314cc
  GuestMem m(c);
  space::draw_light(m, c.arg(0));
  return 0;
}
uint64_t native_draw_pair_pictures(NativeCall& c) {  // 0x3143f
  GuestMem m(c);
  space::draw_pair_pictures(m, c.arg(0));
  return 0;
}
uint64_t native_draw_cleared_box(NativeCall& c) {  // 0x32073
  GuestMem m(c);
  space::draw_cleared_box(m, c.arg(0));
  return 0;
}
uint64_t native_draw_caption_button(NativeCall& c) {  // 0x31649
  GuestMem m(c);
  space::draw_caption_button(m, c.arg(0));
  return 0;
}
uint64_t native_draw_gauge(NativeCall& c) {  // 0x3228c
  GuestMem m(c);
  space::draw_gauge(m, c.arg(0));
  return 0;
}
uint64_t native_draw_text_box(NativeCall& c) {  // 0x328f5
  GuestMem m(c);
  space::draw_text_box(m, c.arg(0), c.arg(1), c.arg(2));
  return 0;
}
uint64_t native_put_picture(NativeCall& c) {  // 0x36113
  GuestMem m(c);
  space::put_picture(m, int32_t(c.arg(0)), int32_t(c.arg(1)), c.arg(2));
  return 0;
}
uint64_t native_draw_items(NativeCall& c) {  // 0x31144
  GuestMem m(c);
  GuestFallback fallback(c);
  space::draw_items(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_button_ready(NativeCall& c) {  // 0x28c01
  GuestMem m(c);
  return space::button_ready(m, c.arg(0)) ? 1 : 0;
}
uint64_t native_slider_ready(NativeCall& c) {  // 0x292cc
  GuestMem m(c);
  return space::slider_ready(m, c.arg(0)) ? 1 : 0;
}
uint64_t native_button_blink(NativeCall& c) {  // 0x28d24
  GuestMem m(c);
  space::button_blink(m, c.arg(0));
  return 0;
}
uint64_t native_box_timer(NativeCall& c) {  // 0x28956
  GuestMem m(c);
  space::box_timer(m, c.arg(0));
  return 0;
}
uint64_t native_toggle_button(NativeCall& c) {  // 0x2900e
  GuestMem m(c);
  GuestFallback fallback(c);
  space::toggle_button(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_refresh_group(NativeCall& c) {  // 0x2abf8
  GuestMem m(c);
  GuestFallback fallback(c);
  space::refresh_group(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_next_key(NativeCall& c) {  // 0x285a7
  GuestMem m(c);
  return space::next_key(m, c.arg(0));
}
uint64_t native_list_node_alloc(NativeCall& c) {  // 0x2b000
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::list_node_alloc(m, fallback);
}
uint64_t native_list_node_free(NativeCall& c) {  // 0x2b1e3
  GuestMem m(c);
  GuestFallback fallback(c);
  space::list_node_free(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_list_push_front(NativeCall& c) {  // 0x2b4c5
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::list_push_front(m, fallback, c.arg(0), c.arg(1));
}
uint64_t native_list_free_all(NativeCall& c) {  // 0x2b5fd
  GuestMem m(c);
  GuestFallback fallback(c);
  space::list_free_all(m, fallback, c.arg(0), c.arg(1));
  return 0;
}
uint64_t native_list_remove(NativeCall& c) {  // 0x2b76f: the new head is also left in the argument's slot
  GuestMem m(c);
  GuestFallback fallback(c);
  const uint32_t list = space::list_remove(m, fallback, c.arg(0), c.arg(1));
  if (c.arg(0) != 0) c.mem.w32(c.esp + 4, list);
  return list;
}
uint64_t native_load_model(NativeCall& c) {  // 0xba4a4
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::load_model(m, fallback, c.esp, c.arg(0));
}
uint64_t native_release_model(NativeCall& c) {  // 0xba96c
  GuestMem m(c);
  GuestFallback fallback(c);
  space::release_model(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_create_entity(NativeCall& c) {  // 0x95298
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::create_entity(m, fallback, c.esp, c.arg(0));
}
uint64_t native_free_entity(NativeCall& c) {  // 0x95500
  GuestMem m(c);
  GuestFallback fallback(c);
  space::free_entity(m, fallback, c.arg(0), c.arg(1) != 0);
  return 0;
}
uint64_t native_remove_ship(NativeCall& c) {  // 0x945f9
  GuestMem m(c);
  GuestFallback fallback(c);
  space::remove_ship(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_clear_blip(NativeCall& c) {  // 0x92ca0
  GuestMem m(c);
  space::clear_blip(m, c.arg(0) & 0xff);
  return 0;
}
uint64_t native_cut_engineering(NativeCall& c) {  // 0x70430
  GuestMem m(c);
  GuestFallback fallback(c);
  space::cut_engineering(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_reset_power(NativeCall& c) {  // 0x71968
  GuestMem m(c);
  space::reset_power(m, c.arg(0));
  return 0;
}
uint64_t native_free_engineering_lists(NativeCall& c) {  // 0x71750
  GuestMem m(c);
  GuestFallback fallback(c);
  space::free_engineering_lists(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_free_engineering(NativeCall& c) {  // 0x70a3c
  GuestMem m(c);
  GuestFallback fallback(c);
  space::free_engineering(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_drop_camera_requests(NativeCall& c) {  // 0x8f619
  GuestMem m(c);
  space::drop_camera_requests(m, c.arg(0));
  return 0;
}
uint64_t native_wipe_sensor_marker(NativeCall& c) {  // 0x8a9c5
  GuestMem m(c);
  space::wipe_sensor_marker(m, c.arg(0));
  return 0;
}
uint64_t native_free_texture_swaps(NativeCall& c) {  // 0x7af06
  GuestMem m(c);
  GuestFallback fallback(c);
  space::free_texture_swaps(m, fallback, c.arg(0), (c.arg(1) & 0xff) != 0);
  return 0;
}
uint64_t native_free_texture(NativeCall& c) {  // 0x88f50
  GuestMem m(c);
  GuestFallback fallback(c);
  space::free_texture(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_free_anim(NativeCall& c) {  // 0x789b4
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::free_anim(m, fallback, c.arg(0));
}
uint64_t native_free_shield_anim(NativeCall& c) {  // 0x93a87
  GuestMem m(c);
  GuestFallback fallback(c);
  space::free_shield_anim(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_free_torpedo_launcher(NativeCall& c) {  // 0x85d5c
  GuestMem m(c);
  GuestFallback fallback(c);
  space::free_torpedo_launcher(m, fallback, c.arg(0), c.arg(1));
  return 0;
}
uint64_t native_stop_torpedoes_of(NativeCall& c) {  // 0x872ea
  GuestMem m(c);
  space::stop_torpedoes_of(m, c.arg(0));
  return 0;
}
uint64_t native_free_phasers(NativeCall& c) {  // 0x8879a
  GuestMem m(c);
  GuestFallback fallback(c);
  space::free_phasers(m, fallback, c.arg(0), c.arg(1));
  return 0;
}
uint64_t native_detach_tactics(NativeCall& c) {  // 0x7d070
  GuestMem m(c);
  GuestFallback fallback(c);
  space::detach_tactics(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_free_tactics(NativeCall& c) {  // 0x7cf24
  GuestMem m(c);
  GuestFallback fallback(c);
  space::free_tactics(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_set_power_level(NativeCall& c) {  // 0x7a2cc
  GuestMem m(c);
  GuestFallback fallback(c);
  space::set_power_level(m, fallback, c.esp, int32_t(c.arg(0)));
  return 0;
}
uint64_t native_battle_stations(NativeCall& c) {  // 0x7a560
  GuestMem m(c);
  GuestFallback fallback(c);
  space::battle_stations(m, fallback);
  return 0;
}
uint64_t native_run_tactics(NativeCall& c) {  // 0x7d458
  GuestMem m(c);
  GuestFallback fallback(c);
  space::run_tactics(m, fallback, c.arg(0), c.esp);
  return 0;
}
uint64_t native_tactics_step(NativeCall& c) {  // 0x7d59e
  GuestMem m(c);
  GuestFallback fallback(c);
  space::tactics_step(m, fallback, c.arg(0), c.esp);
  return 0;
}
uint64_t native_tactics_events(NativeCall& c) {  // 0x7d9b2
  GuestMem m(c);
  GuestFallback fallback(c);
  space::tactics_events(m, fallback, c.arg(0), c.esp);
  return 0;
}
uint64_t native_tactics_event(NativeCall& c) {  // 0x7dd74
  GuestMem m(c);
  GuestFallback fallback(c);
  space::tactics_event(m, fallback, c.arg(0), c.esp);
  return 0;
}
uint64_t native_play_sound(NativeCall& c) {  // 0x74bb4
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::play_sound(m, fallback, c.arg(0), int32_t(c.arg(1)), c.arg(2), uint8_t(c.arg(3)), c.arg(4));
}
uint64_t native_free_channel(NativeCall& c) {  // 0x75719
  GuestMem m(c);
  GuestFallback fallback(c);
  return uint32_t(space::free_channel(m, fallback, uint8_t(c.arg(0))));
}
uint64_t native_sound_busy(NativeCall& c) {  // 0x759d9
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::sound_busy(m, fallback, c.arg(0));
}
uint64_t native_sound_by_id(NativeCall& c) {  // 0x75090
  GuestMem m(c);
  GuestFallback fallback(c);
  space::sound_by_id(m, fallback, int32_t(c.arg(0)), uint8_t(c.arg(1)));
  return 0;
}
uint64_t native_sound_later(NativeCall& c) {  // 0x7515c
  GuestMem m(c);
  GuestFallback fallback(c);
  space::sound_later(m, fallback, int32_t(c.arg(0)), int32_t(c.arg(1)), uint8_t(c.arg(2)));
  return 0;
}
uint64_t native_stop_category(NativeCall& c) {  // 0x75217
  GuestMem m(c);
  GuestFallback fallback(c);
  space::stop_category(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_sound_after(NativeCall& c) {  // 0x75383
  GuestMem m(c);
  GuestFallback fallback(c);
  space::sound_after(m, fallback, int32_t(c.arg(0)), uint8_t(c.arg(1)));
  return 0;
}
uint64_t native_sound_service(NativeCall& c) {  // 0x756a4
  GuestMem m(c);
  GuestFallback fallback(c);
  space::sound_service(m, fallback);
  return 0;
}
uint64_t native_channel_queues(NativeCall& c) {  // 0x75451
  GuestMem m(c);
  GuestFallback fallback(c);
  space::channel_queues(m, fallback);
  return 0;
}
uint64_t native_delayed_sounds(NativeCall& c) {  // 0x752e0
  GuestMem m(c);
  GuestFallback fallback(c);
  space::delayed_sounds(m, fallback);
  return 0;
}
uint64_t native_load_materials(NativeCall& c) {  // 0xbaacc
  GuestMem m(c);
  GuestFallback fallback(c);
  space::load_materials(m, fallback, c.esp, c.arg(0), c.arg(1));
  return 0;
}
uint64_t native_load_texture(NativeCall& c) {  // 0xb9dc8
  GuestMem m(c);
  GuestFallback fallback(c);
  space::load_texture(m, fallback, c.esp, c.arg(0), c.arg(1), c.arg(2));
  return 0;
}
uint64_t native_release_materials(NativeCall& c) {  // 0xbb0a0
  GuestMem m(c);
  GuestFallback fallback(c);
  space::release_materials(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_release_texture(NativeCall& c) {  // 0xbb2fc
  GuestMem m(c);
  GuestFallback fallback(c);
  space::release_texture(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_read_key_event(NativeCall& c) {  // 0x28429
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::read_key_event(m, fallback);
}
uint64_t native_toggle_delegate(NativeCall& c) {  // 0x6b9c3
  GuestMem m(c);
  GuestFallback fallback(c);
  space::toggle_delegate(m, fallback, c.arg(0), c.esp);
  return 0;
}
uint64_t native_delegate_slider(NativeCall& c) {  // 0x6b8c6
  GuestMem m(c);
  space::delegate_slider(m, c.arg(0));
  return 0;
}
uint64_t native_toggle_weapons_lock(NativeCall& c) {  // 0x794a0
  GuestMem m(c);
  GuestFallback fallback(c);
  space::toggle_weapons_lock(m, fallback, c.esp);
  return 0;
}
uint64_t native_weapon_buttons_off(NativeCall& c) {  // 0x6d13c
  GuestMem m(c);
  space::weapon_buttons_off(m);
  return 0;
}
uint64_t native_weapon_buttons_on(NativeCall& c) {  // 0x6d1b4
  GuestMem m(c);
  space::weapon_buttons_on(m);
  return 0;
}
uint64_t native_reset_panel_buttons(NativeCall& c) {  // 0x826a4
  GuestMem m(c);
  space::reset_panel_buttons(m);
  return 0;
}
uint64_t native_new_message_logs(NativeCall& c) {  // 0x92b4e
  GuestMem m(c);
  GuestFallback fallback(c);
  space::new_message_logs(m, fallback);
  return 0;
}
uint64_t native_system_percent(NativeCall& c) {  // 0x6f1f1
  GuestMem m(c);
  return uint32_t(space::system_percent(m, c.arg(0)));
}
uint64_t native_shields_percent(NativeCall& c) {  // 0x6f508
  GuestMem m(c);
  return uint32_t(space::shields_percent(m, c.arg(0)));
}
uint64_t native_engineering_voice(NativeCall& c) {  // 0x7435b
  GuestMem m(c);
  GuestFallback fallback(c);
  space::engineering_voice(m, fallback, int32_t(c.arg(0)), int32_t(c.arg(1)), c.arg(2));
  return 0;
}
uint64_t native_double_view(NativeCall& c) {  // 0xbdc60
  GuestMem m(c);
  space::double_view(m);
  return 0;
}
// The script handlers done natively, each callable alone (for tests through forced calls).
template <std::uint32_t Fn>
uint64_t native_tactic_command(NativeCall& c) {
  GuestMem m(c);
  GuestFallback fallback(c);
  space::tactic_command(m, fallback, Fn, c.arg(0), c.esp);
  return 0;
}
template <std::uint32_t Fn>
uint64_t native_tactic_condition(NativeCall& c) {
  GuestMem m(c);
  GuestFallback fallback(c);
  std::uint8_t out = 0;
  space::tactic_condition(m, fallback, Fn, c.arg(0), out, c.esp);
  return out;
}
uint64_t native_t7ea1b(NativeCall& c) { return native_tactic_command<0x7ea1b>(c); }
uint64_t native_t7ec6f(NativeCall& c) { return native_tactic_command<0x7ec6f>(c); }
uint64_t native_t7efc6(NativeCall& c) { return native_tactic_command<0x7efc6>(c); }
uint64_t native_t7f2b1(NativeCall& c) { return native_tactic_command<0x7f2b1>(c); }
uint64_t native_t7fcda(NativeCall& c) { return native_tactic_condition<0x7fcda>(c); }
uint64_t native_t7ff9c(NativeCall& c) { return native_tactic_condition<0x7ff9c>(c); }
uint64_t native_t80700(NativeCall& c) { return native_tactic_condition<0x80700>(c); }
uint64_t native_t809d1(NativeCall& c) { return native_tactic_condition<0x809d1>(c); }
uint64_t native_t80be4(NativeCall& c) { return native_tactic_condition<0x80be4>(c); }
uint64_t native_redraw_space_screen(NativeCall& c) {  // 0x77265
  GuestMem m(c);
  GuestFallback fallback(c);
  space::redraw_space_screen(m, fallback);
  return 0;
}
uint64_t native_set_system_levels(NativeCall& c) {  // 0x6ed42
  GuestMem m(c);
  GuestFallback fallback(c);
  space::set_system_levels(m, fallback, c.arg(0), c.arg(1), c.arg(2));
  return 0;
}
uint64_t native_passage_frame(NativeCall& c) {  // 0x9677d
  GuestMem m(c);
  GuestFallback fallback(c);
  space::passage_frame(m, fallback, c.arg(0), c.esp);
  return 0;
}
uint64_t native_view_layout(NativeCall& c) {  // 0xb9504
  GuestMem m(c);
  space::view_layout(m);
  return 0;
}
uint64_t native_view_projection(NativeCall& c) {  // 0xb99b4
  GuestMem m(c);
  space::view_projection(m, int32_t(c.arg(0)));
  return 0;
}
uint64_t native_view_rectangle(NativeCall& c) {  // 0xb9744
  GuestMem m(c);
  auto f = [&](int i) { float v; const uint32_t b = c.arg(i); std::memcpy(&v, &b, 4); return v; };
  space::view_rectangle(m, f(0), f(1), f(2), f(3), f(4), f(5), int32_t(c.arg(6)));
  return 0;
}
uint64_t native_view_detail(NativeCall& c) {  // 0xb966c
  GuestMem m(c);
  space::view_detail(m, c.arg(0));
  return 0;
}
uint64_t native_depth_buffer(NativeCall& c) {  // 0xbcc68
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::depth_buffer(m, fallback);
}
uint64_t native_screen_view(NativeCall& c) {  // 0x9a6cf
  GuestMem m(c);
  GuestFallback fallback(c);
  space::screen_view(m, fallback);
  return 0;
}
uint64_t native_load_screen_picture(NativeCall& c) {  // 0x7a4f4
  GuestMem m(c);
  GuestFallback fallback(c);
  space::load_screen_picture(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_toggle_view(NativeCall& c) {  // 0x79bf4
  GuestMem m(c);
  GuestFallback fallback(c);
  space::toggle_view(m, fallback);
  return 0;
}
uint64_t native_power_bars(NativeCall& c) {  // 0x7205a
  GuestMem m(c);
  GuestFallback fallback(c);
  space::power_bars(m, fallback, c.arg(0), c.esp);
  return 0;
}
uint64_t native_decode_gif(NativeCall& c) {  // 0xbeb94
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::decode_gif(m, fallback, c.arg(0), c.esp);
}
uint64_t native_decode_lbm(NativeCall& c) {  // 0xbf428
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::decode_lbm(m, fallback, c.arg(0), c.esp);
}
uint64_t native_decode_pcx(NativeCall& c) {  // 0xbfa1c
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::decode_pcx(m, fallback, c.arg(0));
}
uint64_t native_shut_down_3d(NativeCall& c) {  // 0xbccf8
  GuestMem m(c);
  GuestFallback fallback(c);
  space::shut_down_3d(m, fallback);
  return 0;
}
uint64_t native_stop_table_category(NativeCall& c) {  // 0x751e0
  GuestMem m(c);
  GuestFallback fallback(c);
  space::stop_table_category(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_power_readout_init(NativeCall& c) {  // 0x71eb4
  GuestMem m(c);
  space::power_readout_init(m, c.arg(0), c.arg(1));
  return 0;
}
uint64_t native_set_fade(NativeCall& c) {  // 0x7c71b
  GuestMem m(c);
  space::set_fade(m, c.arg(0), c.arg(1));
  return 0;
}
uint64_t native_free_presets(NativeCall& c) {  // 0x7a497
  GuestMem m(c);
  GuestFallback fallback(c);
  space::free_presets(m, fallback);
  return 0;
}
uint64_t native_free_camera_records(NativeCall& c) {  // 0x8f36d
  GuestMem m(c);
  GuestFallback fallback(c);
  space::free_camera_records(m, fallback);
  return 0;
}
uint64_t native_clear_target_displays(NativeCall& c) {  // 0x91c78
  GuestMem m(c);
  space::clear_target_displays(m);
  return 0;
}
uint64_t native_free_message_log(NativeCall& c) {  // 0x92b94
  GuestMem m(c);
  GuestFallback fallback(c);
  space::free_message_log(m, fallback);
  return 0;
}
uint64_t native_free_ship_list(NativeCall& c) {  // 0x956e6
  GuestMem m(c);
  GuestFallback fallback(c);
  space::free_ship_list(m, fallback);
  return 0;
}
uint64_t native_ship_slots(NativeCall& c) {  // 0x96267
  GuestMem m(c);
  space::ship_slots(m, c.arg(0), c.arg(1));
  return 0;
}
uint64_t native_print_ships(NativeCall& c) {  // 0x9640a
  GuestMem m(c);
  GuestFallback fallback(c);
  space::print_ships(m, fallback);
  return 0;
}
uint64_t native_lookup1680b8(NativeCall& c) {  // 0x96723
  GuestMem m(c);
  return space::lookup_1680b8(m, c.arg(0));
}
uint64_t native_reset_menu(NativeCall& c) {  // 0x977aa
  GuestMem m(c);
  GuestFallback fallback(c);
  space::reset_menu(m, fallback);
  return 0;
}
uint64_t native_default_keys(NativeCall& c) {  // 0x97f53
  GuestMem m(c);
  space::default_keys(m);
  return 0;
}
uint64_t native_to_render_frame(NativeCall& c) {  // 0xbb638
  GuestMem m(c);
  space::to_render_frame(m, c.arg(0), c.arg(1));
  return 0;
}
uint64_t native_set_render_flags(NativeCall& c) {  // 0xbb48c
  GuestMem m(c);
  space::set_render_flags(m, c.arg(0));
  return 0;
}
uint64_t native_add_render_flags(NativeCall& c) {  // 0xbb480
  GuestMem m(c);
  space::add_render_flags(m, c.arg(0));
  return 0;
}
uint64_t native_set_ambient(NativeCall& c) {  // 0xbd8f0
  GuestMem m(c);
  space::set_ambient(m, c.arg(0));
  return 0;
}
uint64_t native_default_ambient(NativeCall& c) {  // 0xbd9bc
  GuestMem m(c);
  space::default_ambient(m);
  return 0;
}
uint64_t native_clear_caches(NativeCall& c) {  // 0xba070
  GuestMem m(c);
  space::clear_caches(m);
  return 0;
}
uint64_t native_free_stars(NativeCall& c) {  // 0x8529c
  GuestMem m(c);
  GuestFallback fallback(c);
  space::free_stars(m, fallback);
  return 0;
}
uint64_t native_free_scanner_buffer(NativeCall& c) {  // 0x85b0f
  GuestMem m(c);
  GuestFallback fallback(c);
  space::free_scanner_buffer(m, fallback);
  return 0;
}
uint64_t native_free_screen_pictures(NativeCall& c) {  // 0x84e3d
  GuestMem m(c);
  GuestFallback fallback(c);
  space::free_screen_pictures(m, fallback);
  return 0;
}
uint64_t native_scatter_stars(NativeCall& c) {  // 0x852bb
  GuestMem m(c);
  space::scatter_stars(m);
  return 0;
}
uint64_t native_make_stars(NativeCall& c) {  // 0x85210
  GuestMem m(c);
  GuestFallback fallback(c);
  space::make_stars(m, fallback);
  return 0;
}
uint64_t native_make_scanner_buffer(NativeCall& c) {  // 0x85a80
  GuestMem m(c);
  GuestFallback fallback(c);
  space::make_scanner_buffer(m, fallback);
  return 0;
}
uint64_t native_free_engineering_screen(NativeCall& c) {  // 0x6cf07
  GuestMem m(c);
  GuestFallback fallback(c);
  space::free_engineering_screen(m, fallback);
  return 0;
}
uint64_t native_free_debris(NativeCall& c) {  // 0x7c45d
  GuestMem m(c);
  GuestFallback fallback(c);
  space::free_debris(m, fallback);
  return 0;
}
uint64_t native_free_explosions(NativeCall& c) {  // 0x7a9d3
  GuestMem m(c);
  GuestFallback fallback(c);
  space::free_explosions(m, fallback);
  return 0;
}
uint64_t native_free_all_tactics(NativeCall& c) {  // 0x7ce40
  GuestMem m(c);
  GuestFallback fallback(c);
  space::free_all_tactics(m, fallback);
  return 0;
}
uint64_t native_default_submeshes(NativeCall& c) {  // 0x7cd62
  GuestMem m(c);
  space::default_submeshes(m, c.arg(0));
  return 0;
}
uint64_t native_attach_tactics(NativeCall& c) {  // 0x7cfdf
  GuestMem m(c);
  GuestFallback fallback(c);
  space::attach_tactics(m, fallback, c.arg(0), c.arg(1));
  return 0;
}
uint64_t native_system_gauge_a(NativeCall& c) {  // 0x86f39
  GuestMem m(c);
  space::system_gauge(m, c.arg(0), c.arg(1), 0xfbce8);
  return 0;
}
uint64_t native_system_gauge_b(NativeCall& c) {  // 0x888b2
  GuestMem m(c);
  space::system_gauge(m, c.arg(0), c.arg(1), 0xfbf26);
  return 0;
}
uint64_t native_sensors_init(NativeCall& c) {  // 0x894b4
  GuestMem m(c);
  space::sensors_init(m);
  return 0;
}
uint64_t native_sensor_record(NativeCall& c) {  // 0x8955b
  GuestMem m(c);
  space::sensor_record(m, c.arg(0), c.arg(1), c.arg(2));
  return 0;
}
uint64_t native_make_camera_records(NativeCall& c) {  // 0x8f250
  GuestMem m(c);
  GuestFallback fallback(c);
  space::make_camera_records(m, fallback);
  return 0;
}
uint64_t native_place_camera(NativeCall& c) {  // 0x8f86e
  GuestMem m(c);
  space::place_camera(m, c.esp);
  return 0;
}
uint64_t native_camera_out_of_ships(NativeCall& c) {  // 0x8faf8
  GuestMem m(c);
  space::camera_out_of_ships(m, c.esp);
  return 0;
}
uint64_t native_load_anim(NativeCall& c) {  // 0x786bc
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::load_anim(m, fallback, c.arg(0), c.esp);
}
uint64_t native_unpack_anim(NativeCall& c) {  // 0x78c4a
  GuestMem m(c);
  GuestFallback fallback(c);
  space::unpack_anim(m, fallback, c.arg(0), c.arg(1));
  return 0;
}
uint64_t native_load_shield_anim(NativeCall& c) {  // 0x93a0d
  GuestMem m(c);
  GuestFallback fallback(c);
  space::load_shield_anim(m, fallback, c.arg(0), c.arg(1), c.esp);
  return 0;
}
uint64_t native_place_ship(NativeCall& c) {  // 0x94bc4
  GuestMem m(c);
  space::place_ship(m, c.arg(0), c.arg(1));
  return 0;
}
uint64_t native_turn_ship(NativeCall& c) {  // 0x94c31
  GuestMem m(c);
  space::turn_ship(m, c.arg(0), c.arg(1), c.arg(2), c.arg(3));
  return 0;
}
uint64_t native_place_blips(NativeCall& c) {  // 0x962ea
  GuestMem m(c);
  space::place_blips(m);
  return 0;
}
uint64_t native_scale_model(NativeCall& c) {  // 0x96c73
  GuestMem m(c);
  [&] { float f; const uint32_t b = c.arg(1); std::memcpy(&f, &b, 4); space::scale_model(m, c.arg(0), f); }();
  return 0;
}
uint64_t native_load_explosions(NativeCall& c) {  // 0x7a941
  GuestMem m(c);
  GuestFallback fallback(c);
  space::load_explosions(m, fallback, c.esp);
  return 0;
}
uint64_t native_make_phaser_emitter(NativeCall& c) {  // 0x85b38
  GuestMem m(c);
  GuestFallback fallback(c);
  space::make_phaser_emitter(m, fallback, c.arg(0), c.arg(1), c.esp);
  return 0;
}
uint64_t native_full_sliders(NativeCall& c) {  // 0x79164
  GuestMem m(c);
  space::full_sliders(m);
  return 0;
}
uint64_t native_raise_shields(NativeCall& c) {  // 0x79303
  GuestMem m(c);
  GuestFallback fallback(c);
  space::raise_shields(m, fallback, (c.arg(0) & 0xff) != 0);
  return 0;
}
uint64_t native_choose_power_level(NativeCall& c) {  // 0x7a025
  GuestMem m(c);
  GuestFallback fallback(c);
  space::choose_power_level(m, fallback, int32_t(c.arg(0)), c.esp);
  return 0;
}
uint64_t native_make_phaser_banks(NativeCall& c) {  // 0x882a1
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::make_phaser_banks(m, fallback, c.arg(0), c.arg(1), c.esp);
}
uint64_t native_load_screen_pictures(NativeCall& c) {  // 0x84cd6
  GuestMem m(c);
  GuestFallback fallback(c);
  space::load_screen_pictures(m, fallback);
  return 0;
}
uint64_t native_show_space_screen(NativeCall& c) {  // 0x84ec5
  GuestMem m(c);
  GuestFallback fallback(c);
  space::show_space_screen(m, fallback, c.esp);
  return 0;
}
uint64_t native_ship_kind_of(NativeCall& c) {  // 0x964d2
  GuestMem m(c);
  return uint32_t(space::ship_kind_of(m, c.arg(0), c.arg(1)));
}
uint64_t native_ship_descriptions(NativeCall& c) {  // 0x932db
  GuestMem m(c);
  GuestFallback fallback(c);
  space::ship_descriptions(m, fallback, c.esp);
  return 0;
}
uint64_t native_load_picture_texture(NativeCall& c) {  // 0x88da0
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::load_picture_texture(m, fallback, c.arg(0), c.esp);
}
uint64_t native_load_texture_set(NativeCall& c) {  // 0x7aa35
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::load_texture_set(m, fallback, c.arg(0), c.esp);
}
uint64_t native_str_cmp_wrap(NativeCall& c) {  // 0x9ab62
  GuestMem m(c);
  return uint32_t(space::str_cmp(m, c.arg(0), c.arg(1)));
}
uint64_t native_find_model(NativeCall& c) {  // 0xbb1c4
  GuestMem m(c);
  return space::find_model(m, c.arg(0));
}
uint64_t native_start3d(NativeCall& c) {  // 0xbcbdc
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::start_3d(m, fallback);
}
uint64_t native_build_shade_table(NativeCall& c) {  // 0xc0384
  GuestMem m(c);
  space::build_shade_table(m);
  return 0;
}
uint64_t native_set_light_colour(NativeCall& c) {  // 0xbd8b0
  GuestMem m(c);
  space::set_light_colour(m, int32_t(c.arg(0)), int32_t(c.arg(1)), int32_t(c.arg(2)));
  return 0;
}
uint64_t native_add_direction_light(NativeCall& c) {  // 0xbd8fc
  GuestMem m(c);
  return space::add_direction_light(m, c.arg(0), c.arg(1), [&] { float f; const uint32_t b = c.arg(2); std::memcpy(&f, &b, 4); return f; }());
}
uint64_t native_add_point_light(NativeCall& c) {  // 0xbd970
  GuestMem m(c);
  return space::add_point_light(m, c.arg(0), c.arg(1), [&] { float f; const uint32_t b = c.arg(2); std::memcpy(&f, &b, 4); return f; }());
}
uint64_t native_build_colour_cube(NativeCall& c) {  // 0xc065c
  GuestMem m(c);
  space::build_colour_cube(m);
  return 0;
}
uint64_t native_build_blend_table(NativeCall& c) {  // 0xbfca0
  GuestMem m(c);
  space::build_blend_table(m);
  return 0;
}
uint64_t native_build_fade_table(NativeCall& c) {  // 0xbfff4
  GuestMem m(c);
  space::build_fade_table(m);
  return 0;
}
uint64_t native_build_haze_table(NativeCall& c) {  // 0xc01f4
  GuestMem m(c);
  space::build_haze_table(m, int32_t(c.arg(0)), int32_t(c.arg(1)), int32_t(c.arg(2)));
  return 0;
}
uint64_t native_set3d_palette(NativeCall& c) {  // 0xc00c8
  GuestMem m(c);
  GuestFallback fallback(c);
  space::set_3d_palette(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_make_engineering(NativeCall& c) {  // 0x70513
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::make_engineering(m, fallback, c.arg(0));
}
uint64_t native_engineering_lists(NativeCall& c) {  // 0x70a96
  GuestMem m(c);
  GuestFallback fallback(c);
  space::engineering_lists(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_systems_full(NativeCall& c) {  // 0x76240
  GuestMem m(c);
  space::systems_full(m, c.arg(0));
  return 0;
}
uint64_t native_engineering_readouts(NativeCall& c) {  // 0x70220
  GuestMem m(c);
  GuestFallback fallback(c);
  space::engineering_readouts(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_scale_systems(NativeCall& c) {  // 0x708ba
  GuestMem m(c);
  space::scale_systems(m, c.arg(0), c.arg(1), int32_t(c.arg(2)));
  return 0;
}
uint64_t native_cut_systems(NativeCall& c) {  // 0x76705
  GuestMem m(c);
  space::cut_systems(m, c.arg(0), c.arg(1), [&] { float f; const uint32_t b = c.arg(2); std::memcpy(&f, &b, 4); return f; }());
  return 0;
}
uint64_t native_level_systems(NativeCall& c) {  // 0x76794
  GuestMem m(c);
  space::level_systems(m, c.arg(0), c.arg(1), [&] { float f; const uint32_t b = c.arg(2); std::memcpy(&f, &b, 4); return f; }());
  return 0;
}
uint64_t native_repair_all(NativeCall& c) {  // 0x76aea
  GuestMem m(c);
  space::repair_all(m, c.arg(0));
  return 0;
}
uint64_t native_run_hook_effects(NativeCall& c) {  // 0x7696e
  GuestMem m(c);
  GuestFallback fallback(c);
  return uint32_t(space::run_hook_effects(m, fallback, c.arg(0)));
}
uint64_t native_install_space_handlers(NativeCall& c) {  // 0x78e8c
  GuestMem m(c);
  space::install_space_handlers(m);
  return 0;
}
uint64_t native_game_clock(NativeCall& c) {  // 0x13b74
  GuestMem m(c);
  return space::game_clock(m);
}
uint64_t native_set_clip(NativeCall& c) {  // 0x14840
  GuestMem m(c);
  GuestFallback fallback(c);
  space::set_clip(m, fallback, c.arg(0), c.arg(1), c.arg(2), c.arg(3));
  return 0;
}
uint64_t native_mouse_track_on(NativeCall& c) {  // 0x28274
  GuestMem m(c);
  space::mouse_track_on(m);
  return 0;
}
uint64_t native_mouse_track_off(NativeCall& c) {  // 0x28294
  GuestMem m(c);
  space::mouse_track_off(m);
  return 0;
}
uint64_t native_clear_target_slot(NativeCall& c) {  // 0x8f5ed
  GuestMem m(c);
  space::clear_target_slot(m);
  return 0;
}
uint64_t native_panel_init(NativeCall& c) {  // 0x28834
  GuestMem m(c);
  space::panel_init(m, c.arg(0));
  return 0;
}
uint64_t native_add_sliders(NativeCall& c) {  // 0x29621
  GuestMem m(c);
  space::add_sliders(m, c.arg(0), c.arg(1), c.arg(2), c.arg(3));
  return 0;
}
uint64_t native_add_labels(NativeCall& c) {  // 0x298dc
  GuestMem m(c);
  space::add_labels(m, c.arg(0), c.arg(1), c.arg(2), c.arg(3));
  return 0;
}
uint64_t native_add_hotspots(NativeCall& c) {  // 0x29a2e
  GuestMem m(c);
  space::add_hotspots(m, c.arg(0), c.arg(1), c.arg(2), c.arg(3));
  return 0;
}
uint64_t native_add_buttons(NativeCall& c) {  // 0x29b70
  GuestMem m(c);
  space::add_buttons(m, c.arg(0), c.arg(1), c.arg(2), c.arg(3));
  return 0;
}
uint64_t native_add_toggles(NativeCall& c) {  // 0x29cde
  GuestMem m(c);
  space::add_toggles(m, c.arg(0), c.arg(1), c.arg(2), c.arg(3));
  return 0;
}
uint64_t native_add_areas(NativeCall& c) {  // 0x29e6a
  GuestMem m(c);
  space::add_areas(m, c.arg(0), c.arg(1), c.arg(2), c.arg(3));
  return 0;
}
uint64_t native_add_area(NativeCall& c) {  // 0x29f96
  GuestMem m(c);
  space::add_area(m, c.arg(0), c.arg(1), c.arg(2));
  return 0;
}
uint64_t native_add_drop_areas(NativeCall& c) {  // 0x2a0a1
  GuestMem m(c);
  space::add_drop_areas(m, c.arg(0), c.arg(1), c.arg(2), c.arg(3));
  return 0;
}
uint64_t native_add_lists(NativeCall& c) {  // 0x2a2d8
  GuestMem m(c);
  space::add_lists(m, c.arg(0), c.arg(1), c.arg(2), c.arg(3));
  return 0;
}
uint64_t native_add_picture(NativeCall& c) {  // 0x2a479
  GuestMem m(c);
  space::add_picture(m, c.arg(0), c.arg(1), c.arg(2));
  return 0;
}
uint64_t native_add_frame(NativeCall& c) {  // 0x2a6cf
  GuestMem m(c);
  space::add_frame(m, c.arg(0), c.arg(1), c.arg(2));
  return 0;
}
uint64_t native_add_button(NativeCall& c) {  // 0x2a7cb
  GuestMem m(c);
  space::add_button(m, c.arg(0), c.arg(1), c.arg(2));
  return 0;
}
uint64_t native_add_meter(NativeCall& c) {  // 0x2aa87
  GuestMem m(c);
  space::add_meter(m, c.arg(0), c.arg(1), c.arg(2));
  return 0;
}
uint64_t native_ring_widgets(NativeCall& c) {  // 0x2ab93
  GuestMem m(c);
  space::ring_widgets(m, c.arg(0), c.arg(1), c.arg(2));
  return 0;
}
uint64_t native_build_space_panels(NativeCall& c) {  // 0x83436
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::build_space_panels(m, fallback, c.esp);
}
uint64_t native_load_encounters(NativeCall& c) {  // 0xa0da4
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::load_encounters(m, fallback, int32_t(c.arg(0)), c.esp);
}
uint64_t native_new_ship_lists(NativeCall& c) {  // 0x95595
  GuestMem m(c);
  GuestFallback fallback(c);
  space::new_ship_lists(m, fallback, c.esp);
  return 0;
}
uint64_t native_str_dup(NativeCall& c) {  // 0x27a08
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::str_dup(m, fallback, c.arg(0));
}
uint64_t native_create_ship(NativeCall& c) {  // 0x93ac8
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::create_ship(m, fallback, int32_t(c.arg(0)), c.arg(1), c.arg(2), c.arg(3), c.esp);
}
uint64_t native_setup_encounter(NativeCall& c) {  // 0x95753
  GuestMem m(c);
  GuestFallback fallback(c);
  space::setup_encounter(m, fallback, c.arg(0), c.esp);
  return 0;
}
uint64_t native_load_options(NativeCall& c) {  // 0x9a387
  GuestMem m(c);
  GuestFallback fallback(c);
  space::load_options(m, fallback, c.esp);
  return 0;
}
uint64_t native_help_screen(NativeCall& c) {  // 0x97e30
  GuestMem m(c);
  GuestFallback fallback(c);
  space::help_screen(m, fallback, c.esp);
  return 0;
}
uint64_t native_help_open(NativeCall& c) {  // 0x98042
  GuestMem m(c);
  GuestFallback fallback(c);
  space::help_open(m, fallback);
  return 0;
}
uint64_t native_help_loop(NativeCall& c) {  // 0x98384
  GuestMem m(c);
  GuestFallback fallback(c);
  space::help_loop(m, fallback, c.esp);
  return 0;
}
uint64_t native_help_close(NativeCall& c) {  // 0x996e9
  GuestMem m(c);
  GuestFallback fallback(c);
  space::help_close(m, fallback);
  return 0;
}
uint64_t native_help_key_name(NativeCall& c) {  // 0x97fec
  GuestMem m(c);
  return space::help_key_name(m, c.arg(0));
}
uint64_t native_help_key_rows(NativeCall& c) {  // 0x98288
  GuestMem m(c);
  space::help_key_rows(m);
  return 0;
}
uint64_t native_help_key_row(NativeCall& c) {  // 0x99555
  GuestMem m(c);
  space::help_key_row(m, int32_t(c.arg(0)), c.arg(1), c.arg(2), (c.arg(3) & 0xff) != 0);
  return 0;
}
uint64_t native_help_key_row_error(NativeCall& c) {  // 0x99b33
  GuestMem m(c);
  space::help_key_row_error(m, int32_t(c.arg(0)));
  return 0;
}
uint64_t native_help_duplicates(NativeCall& c) {  // 0x99a56
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::help_duplicates(m, fallback) ? 1 : 0;
}
uint64_t native_help_switch(NativeCall& c) {  // 0x99f74
  GuestMem m(c);
  space::help_switch(m, int32_t(c.arg(0)), int32_t(c.arg(1)), c.arg(2), c.arg(3), c.arg(4));
  return 0;
}
uint64_t native_help_detail_lines(NativeCall& c) {  // 0x9a0cc
  GuestMem m(c);
  space::help_detail_lines(m);
  return 0;
}
uint64_t native_help_sound(NativeCall& c) {  // 0x9a1f3
  GuestMem m(c);
  GuestFallback fallback(c);
  space::help_sound(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_help_switch_press(NativeCall& c) {  // 0x99c17
  GuestMem m(c);
  GuestFallback fallback(c);
  space::help_switch_press(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_help_button_press(NativeCall& c) {  // 0x9980f
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::help_button_press(m, fallback, c.arg(0), c.esp) ? 1 : 0;
}
uint64_t native_help_save_options(NativeCall& c) {  // 0x9a277
  GuestMem m(c);
  GuestFallback fallback(c);
  space::help_save_options(m, fallback, c.esp);
  return 0;
}
uint64_t native_release_bridge_sounds(NativeCall& c) {  // 0x6231d
  GuestMem m(c);
  GuestFallback fallback(c);
  space::release_bridge_sounds(m, fallback, int16_t(c.arg(0)));
  return 0;
}
uint64_t native_load_tactics_file(NativeCall& c) {  // 0x7d0c1
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::load_tactics_file(m, fallback, c.arg(0));
}
uint64_t native_room_setup(NativeCall& c) {  // 0x8166c
  GuestMem m(c);
  GuestFallback fallback(c);
  return uint32_t(space::room_setup(m, fallback, c.esp));
}
uint64_t native_room_teardown(NativeCall& c) {  // 0x8136a
  GuestMem m(c);
  GuestFallback fallback(c);
  return uint32_t(space::room_teardown(m, fallback, c.esp));
}
uint64_t native_combat_room(NativeCall& c) {  // 0x80e90
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::combat_room(m, fallback, c.esp);
}
uint64_t native_empty71e95(NativeCall& c) {  // 0x71e95
  GuestMem m(c);
  (void)0;
  return 0;
}
uint64_t native_empty75682(NativeCall& c) {  // 0x75682
  GuestMem m(c);
  (void)0;
  return 0;
}
uint64_t native_empty75693(NativeCall& c) {  // 0x75693
  GuestMem m(c);
  (void)0;
  return 0;
}
uint64_t native_kill_event(NativeCall& c) {  // 0x76fb9
  GuestMem m(c);
  GuestFallback fallback(c);
  space::kill_event(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_engage(NativeCall& c) {  // 0x97545
  GuestMem m(c);
  GuestFallback fallback(c);
  space::engage(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_restart_tactics(NativeCall& c) {  // 0x7e149
  GuestMem m(c);
  GuestFallback fallback(c);
  space::restart_tactics(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_unpack_picture(NativeCall& c) {  // 0x333ad
  GuestMem m(c);
  space::unpack_picture(m, c.arg(0), c.arg(1), c.arg(2), c.arg(3));
  return 0;
}
uint64_t native_menu_rebuild(NativeCall& c) {
  GuestMem m(c);
  GuestFallback fallback(c);
  space::menu_rebuild(m, fallback);
  return 0;
}
uint64_t native_menu_add_group(NativeCall& c) {
  GuestMem m(c);
  GuestFallback fallback(c);
  space::menu_add_group(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_menu_end_group(NativeCall& c) {
  GuestMem m(c);
  GuestFallback fallback(c);
  space::menu_end_group(m, fallback, c.arg(0), c.esp);
  return 0;
}
uint64_t native_menu_add_entry(NativeCall& c) {
  GuestMem m(c);
  GuestFallback fallback(c);
  space::menu_add_entry(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_menu_remove_entry(NativeCall& c) {
  GuestMem m(c);
  GuestFallback fallback(c);
  space::menu_remove_entry(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_menu_open_group(NativeCall& c) {
  GuestMem m(c);
  GuestFallback fallback(c);
  space::menu_open_group(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_menu_close_group(NativeCall& c) {
  GuestMem m(c);
  GuestFallback fallback(c);
  space::menu_close_group(m, fallback, c.arg(0));
  return 0;
}
uint64_t native_target_arrow(NativeCall& c) {  // 0x9694c
  GuestMem m(c);
  GuestFallback fallback(c);
  space::target_arrow(m, fallback);
  return 0;
}
uint64_t native_cycle_target(NativeCall& c) {  // 0x951c1 (step)
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::cycle_target(m, fallback, std::int32_t(c.arg(0)));
}
uint64_t native_object_under_mouse(NativeCall& c) {  // 0x84f9c (mouse record)
  GuestMem m(c);
  return space::object_under_mouse(m, c.arg(0));
}
uint64_t native_cycle_camera(NativeCall& c) {  // 0x8f924
  GuestMem m(c);
  space::cycle_camera(m);
  return 0;
}
uint64_t native_camera_above_ships(NativeCall& c) {  // 0x91175
  GuestMem m(c);
  space::camera_above_ships(m);
  return 0;
}
uint64_t native_camera_look_at_point(NativeCall& c) {  // 0x90537
  GuestMem m(c);
  return space::camera_look_at_point(m);
}
uint64_t native_camera_fly_in(NativeCall& c) {  // 0x907ae
  GuestMem m(c);
  return space::camera_fly_in(m);
}
uint64_t native_camera_hold(NativeCall& c) {  // 0x90e5f / 0x910df / 0x9112a
  GuestMem m(c);
  return space::camera_hold(m);
}
uint64_t native_camera_front(NativeCall& c) {  // 0x8fe04
  GuestMem m(c);
  return space::camera_front(m);
}
uint64_t native_camera_turned_behind(NativeCall& c) {  // 0x90c4b
  GuestMem m(c);
  return space::camera_turned_behind(m);
}
uint64_t native_camera_saved_view(NativeCall& c) {  // 0x9031e
  GuestMem m(c);
  return space::camera_saved_view(m);
}
uint64_t native_camera_top_view(NativeCall& c) {  // 0x906a2
  GuestMem m(c);
  return space::camera_top_view(m);
}
uint64_t native_camera_saved_view_request(NativeCall& c) {  // 0x8fe75
  GuestMem m(c);
  return space::camera_saved_view_request(m);
}

uint64_t native_shield_damage(NativeCall& c) {  // 0x6d830 (record, which, amount)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::shield_damage(m, fallback, c.arg(0), std::int32_t(c.arg(1)), std::int32_t(c.arg(2)), c.esp - 0x10);
  return 0;
}

uint64_t native_torpedo_damage(NativeCall& c) {  // 0x6def7 (record, which)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::torpedo_damage(m, fallback, c.arg(0), std::int32_t(c.arg(1)), c.esp - 0x10);
  return 0;
}

uint64_t native_draw_phasers(NativeCall& c) {  // 0x87ec7 (ship)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::draw_phasers(m, fallback, c.arg(0), c.esp);
  return 0;
}

uint64_t native_detonation_countdown(NativeCall& c) {  // 0x7ca4d (ship)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::detonation_countdown(m, fallback, c.arg(0), c.esp);
  return 0;
}

uint64_t native_start_explosion(NativeCall& c) {  // 0x7a6e0 (object)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::start_explosion(m, fallback, c.arg(0));
  return 0;
}

uint64_t native_shield_hit(NativeCall& c) {  // 0x93642 (ship, side, shield)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::shield_hit(m, fallback, c.arg(0), c.arg(1), std::int32_t(c.arg(2)));
  return 0;
}

uint64_t native_explosion_effect(NativeCall& c) {  // 0x7a826 (object)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::explosion_effect(m, fallback, c.arg(0));
  return 0;
}

uint64_t native_fade_effect(NativeCall& c) {  // 0x7c614 (object)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::fade_effect(m, fallback, c.arg(0));
  return 0;
}

uint64_t native_torpedoes(NativeCall& c) {  // 0x868ee
  GuestMem m(c);
  GuestFallback fallback(c);
  space::torpedoes(m, fallback, c.esp);
  return 0;
}
uint64_t native_homing_step(NativeCall& c) {  // 0x86e55 (difference)
  return uint32_t(space::homing_step(int32_t(c.arg(0))));
}

uint64_t native_sensor_grid(NativeCall& c) {  // 0x897a2 (ships, count)
  GuestMem m(c);
  space::sensor_grid(m, c.arg(0), c.arg(1));
  return 0;
}
uint64_t native_draw_line(NativeCall& c) {  // 0x34e62 (x1, y1, x2, y2, colour)
  GuestMem m(c);
  space::draw_line(m, c.arg(0), c.arg(1), c.arg(2), c.arg(3), c.arg(4));
  return 0;
}
uint64_t native_sensor_efficiency(NativeCall& c) {  // 0x6fe95 (record)
  GuestMem m(c);
  return uint32_t(space::sensor_efficiency(m, c.arg(0)));
}

uint64_t native_sensor_positions(NativeCall& c) {  // 0x89c4b (ships, count)
  GuestMem m(c);
  space::sensor_positions(m, c.arg(0), c.arg(1));
  return 0;
}
uint64_t native_sensor_trail(NativeCall& c) {  // 0x8acd7 (ship, history, colour)
  GuestMem m(c);
  space::sensor_trail(m, c.arg(0), c.arg(1), uint8_t(c.arg(2)));
  return 0;
}
uint64_t native_sensor_marks(NativeCall& c) {  // 0x89ef5 (ships, count)
  GuestMem m(c);
  space::sensor_marks(m, c.arg(0), c.arg(1));
  return 0;
}

uint64_t native_sensor_display(NativeCall& c) {  // 0x895f9
  GuestMem m(c);
  GuestFallback fallback(c);
  space::sensor_display(m, fallback);
  return 0;
}
uint64_t native_sensor_torpedoes(NativeCall& c) {  // 0x8b3cc
  GuestMem m(c);
  space::sensor_torpedoes(m);
  return 0;
}

uint64_t native_weapon_readouts(NativeCall& c) {  // 0x86fac (shown)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::weapon_readouts(m, fallback, int32_t(c.arg(0)));
  return 0;
}
uint64_t native_system_gauges(NativeCall& c) {  // 0x88919 (reset)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::system_gauges(m, fallback, c.arg(0) != 0);
  return 0;
}

uint64_t native_scanner_status(NativeCall& c) {  // 0x9268d
  GuestMem m(c);
  GuestFallback fallback(c);
  // The original prints into a local buffer at -0x48(%ebp): 0x58 below the stack pointer at entry.
  space::scanner_status(m, fallback, c.esp - 0x58);
  return 0;
}

uint64_t native_hit_side(NativeCall& c) {  // 0x8aac1 (ship, point)
  GuestMem m(c);
  return space::hit_side(m, c.arg(0), c.arg(1));
}

uint64_t native_select_target(NativeCall& c) {  // 0x91368 (ship)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::select_target(m, fallback, c.arg(0));
  return 0;
}

uint64_t native_log_message(NativeCall& c) {  // 0x92bc8 (log, text)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::log_message(m, fallback, c.arg(0), c.arg(1));
  return 0;
}

uint64_t native_retarget_torpedo(NativeCall& c) {  // 0x87185 (torpedo)
  GuestMem m(c);
  GuestFallback fallback(c);
  return space::retarget_torpedo(m, fallback, c.arg(0));
}

uint64_t native_swap_texture(NativeCall& c) {  // 0x7b030 (object, k)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::swap_texture(m, fallback, c.arg(0), int32_t(c.arg(1)));
  return 0;
}

uint64_t native_computer_engineer(NativeCall& c) {  // 0x75adc (record)
  GuestMem m(c);
  GuestFallback fallback(c);
  space::computer_engineer(m, fallback, c.arg(0), c.esp);
  return 0;
}
uint64_t native_engineer_decides(NativeCall& c) {  // 0x75d5e (record, decide)
  GuestMem m(c);
  GuestFallback fallback(c);
  return uint32_t(space::engineer_decides(m, fallback, c.arg(0), uint8_t(c.arg(1)) != 0, c.esp));
}
uint64_t native_enemy_condition(NativeCall& c) {  // 0x75c38 (record)
  GuestMem m(c);
  GuestFallback fallback(c);
  return uint32_t(space::enemy_condition(m, fallback, c.arg(0)));
}

}  // namespace afu::dos
