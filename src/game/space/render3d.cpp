// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/render3d.h"

#include "afu/space/gpu_capture.h"
#include "afu/space/math3d.h"

namespace afu::space {

namespace {
constexpr std::uint32_t kMatrix = 0x2132cc, kVerts = 0x2132fc, kUsed = 0x211f44, kFaceVis = 0x2355dc;
constexpr std::uint32_t kEye = 0x236964, kOrigin = 0x236974, kRel = 0x23698c, kObject = 0x236984;

void read_matrix(Mem& m, std::uint32_t a, float* f) { m.rfv(a, f, 9); }
void write_floats(Mem& m, std::uint32_t a, const float* f, int n) {
  for (int k = 0; k < n; ++k) m.wf(a + 4 * std::uint32_t(k), f[k]);
}
void clear(Mem& m, std::uint32_t a, std::uint32_t n) {
  for (std::uint32_t k = 0; k < n; ++k) m.w8(a + k, 0);
}
// out = v · matrix, all in memory (the matrix and v read before out is written: no overlap here).
void transform_mem(Mem& m, std::uint32_t out, std::uint32_t v, std::uint32_t matrix) {
  float a[3], mat[9], o[3];
  m.rfv(v, a, 3);
  read_matrix(m, matrix, mat);
  transform(o, a, mat);
  write_floats(m, out, o, 3);
}
}  // namespace

View3D view_of(Mem& m) {
  View3D v;
  v.left_slope = m.rd(m.g(0x211e6c));
  v.right_slope = m.rd(m.g(0x211e64));
  v.top_slope = m.rd(m.g(0x211e84));
  v.bottom_slope = m.rd(m.g(0x211e8c));
  v.depth_scale = m.rd(m.g(0x1024c4));
  v.x_scale = m.rd(m.g(0x211e74));
  v.y_scale = m.rd(m.g(0x211e7c));
  v.half = m.rd(m.g(0x1024cc));
  v.centre_x = std::int32_t(m.r32(m.g(0x211ecc)));
  v.centre_y = std::int32_t(m.r32(m.g(0x211ec8)));
  v.min_x = std::int32_t(m.r32(m.g(0x211efc)));
  v.max_x = std::int32_t(m.r32(m.g(0x211ee0)));
  v.min_y = std::int32_t(m.r32(m.g(0x211f18)));
  v.max_y = std::int32_t(m.r32(m.g(0x211edc)));
  return v;
}

void project_at(Mem& m, const View3D& view, std::uint32_t a) {
  ProjVertex p;
  p.x = m.rf(a + 0xc);
  p.y = m.rf(a + 0x10);
  p.z = m.rf(a + 0x14);
  p.depth = std::int32_t(m.r32(a + 8));
  const std::int32_t depth_before = p.depth;
  project_vertex(view, p);
  m.w32(a + 0x18, p.clip);
  m.w32(a + 4, std::uint32_t(p.sy));
  m.w32(a, std::uint32_t(p.sx));
  if (p.depth != depth_before) m.w32(a + 8, std::uint32_t(p.depth));
}

namespace {
void transform_some(Mem& m, std::uint32_t mesh, bool used_only) {
  std::int32_t count = std::int32_t(m.r32(mesh));
  std::uint32_t model = m.r32(mesh + 0xc);
  if (count < 0) {
    count = -count;
    float mat[9];
    inverse_rotation_matrix(0, 0, std::int32_t(m.r32(m.g(0x211f24))), mat);
    write_floats(m, m.g(kMatrix), mat, 9);
  }
  const View3D view = view_of(m);
  float mat[9], origin[3];
  read_matrix(m, m.g(kMatrix), mat);
  m.rfv(m.g(kOrigin), origin, 3);
  for (std::int32_t i = 0; i < count; ++i, model += 0xc) {
    if (used_only && !m.r8(m.g(kUsed) + std::uint32_t(i))) continue;
    const std::uint32_t v = m.g(kVerts) + 0x1c * std::uint32_t(i);
    float in[3], out[3];
    m.rfv(model, in, 3);
    transform(out, in, mat);
    m.wf(v + 0xc, float(double(origin[0]) + double(out[0])));
    m.wf(v + 0x10, float(double(origin[1]) + double(out[1])));
    m.wf(v + 0x14, float(double(origin[2]) + double(out[2])));
    project_at(m, view, v);
  }
}
}  // namespace

void transform_vertices(Mem& m, std::uint32_t mesh) { transform_some(m, mesh, true); }
void transform_all_vertices(Mem& m, std::uint32_t mesh) { transform_some(m, mesh, false); }

void face_visibility(Mem& m, std::uint32_t mesh) {
  const std::int32_t vertex_count = std::int32_t(m.r32(mesh));
  std::uint32_t left = m.r32(mesh + 4);
  const std::uint32_t type = m.r32(mesh + 8);
  std::uint32_t plane = m.r32(m.g(0x2369b4));
  if (type == 2 || type == 3) {
    const int corners = type == 2 ? 3 : 4;
    std::uint32_t q = m.r32(mesh + 0x1c);
    std::uint32_t n = m.r32(m.g(0x2369d4));
    std::uint32_t vis = m.g(kFaceVis);
    float eye[3];
    m.rfv(m.g(kEye), eye, 3);
    for (; left != 0; --left, n += 0xc, q += 2 * std::uint32_t(1 + corners)) {
      float nv[3];
      m.rfv(n, nv, 3);
      const double dot = (double(nv[1]) * double(eye[1]) + double(nv[0]) * double(eye[0])) + double(nv[2]) * double(eye[2]);
      const bool facing = !(dot >= double(m.rf(plane)));
      plane += 4;
      std::uint8_t v;
      if (vertex_count < 0) v = facing ? 1 : 2;
      else v = facing ? 1 : (m.r16(q) & 0x8000) ? 2 : 0;
      m.w8(vis++, v);
      if (v)
        for (int k = 1; k <= corners; ++k) {
          const std::uint32_t at = m.g(kUsed) + std::uint32_t(std::int32_t(std::int16_t(m.r16(q + 2 * std::uint32_t(k)))));
          m.w8(at, std::uint8_t(m.r8(at) + 1));
        }
    }
  }
  m.w32(m.g(0x2369b4), plane);
}

void lights_for_object(Mem& m, std::uint32_t object) {
  const std::uint32_t count = m.r32(m.g(0x23707c));
  float inv[9];
  read_matrix(m, object + 0x4c, inv);
  for (std::uint32_t i = 0; i < count; ++i) {
    const std::uint32_t l = m.g(0x236f64) + 0x1c * i;
    float src[3], out[3];
    if (m.r32(l) == 0) {
      for (int k = 0; k < 3; ++k) src[k] = float(double(m.rf(object + 4 * std::uint32_t(k))) - double(m.rf(l + 4 + 4 * std::uint32_t(k))));
      normalize(src, src);
    } else {
      m.rfv(l + 4, src, 3);
    }
    transform(out, src, inv);
    write_floats(m, l + 0x10, out, 3);
  }
}

void render_submeshes(Mem& m, RenderHost& host, std::uint32_t list, std::uint32_t flags) {
  const std::uint32_t obj = m.r32(m.g(kObject));
  float inv[9];
  inverse_rotation_matrix(std::int32_t(m.r32(obj + 0xc)), std::int32_t(m.r32(obj + 0x10)), std::int32_t(m.r32(obj + 0x14)), inv);
  write_floats(m, obj + 0x4c, inv, 9);
  transform_mem(m, m.g(kEye), m.g(kRel), obj + 0x4c);
  lights_for_object(m, obj);
  std::int32_t count = std::int32_t(m.r32(list + 4));
  std::uint32_t hidden;
  if (count < 0) {
    const std::uint32_t program = m.r32(list + 0x28);
    count = -count;
    hidden = m.r32(program);
    clear(m, hidden, std::uint32_t(count));
    host.order_submeshes(program);
  } else {
    hidden = m.r32(list + 0x28);
  }
  m.w32(m.g(0x236988), m.r32(list + 0xc));
  m.w32(m.g(0x2369dc), flags | m.r32(m.g(0x236980)));
  std::uint32_t sm = m.r32(list + 8);
  for (std::int32_t i = 0; i < count; ++i, sm += 0x2c) {
    if (m.r8(hidden++)) continue;
    m.w32(m.g(0x2369e0), m.r32(sm + 0x14));
    m.w32(m.g(0x2369ec), m.r32(sm + 0x10));
    m.w32(m.g(0x2369d8), m.r32(sm + 0x18));
    const std::uint32_t type = m.r32(sm + 8);
    if (type != 2 && type != 3) continue;
    const std::int32_t vc = std::int32_t(m.r32(sm));
    clear(m, m.g(kUsed), std::uint32_t(vc < 0 ? -vc : vc));
    m.w32(m.g(0x2369d4), m.r32(sm + 0x24));
    m.w32(m.g(0x2369cc), m.r32(sm + 0x20));
    m.w32(m.g(0x2369b4), m.r32(sm + 0x28));
    face_visibility(m, sm);
    transform_vertices(m, sm);
    emit_polygons(m, host, sm);
  }
}

void render_object(Mem& m, RenderHost& host, std::uint32_t obj) {
  m.w32(m.g(kObject), obj);
  m.w32(m.g(0x236a08), 0);
  m.w32(m.g(0x236a04), 0xffff);
  m.w32(m.g(0x2369fc), 0xffff);
  m.w32(m.g(0x2369f8), 0xffff0001);
  m.w32(m.g(0x236a00), 0xffff0001);
  for (int k = 0; k < 3; ++k)
    m.wf(m.g(kRel) + 4 * std::uint32_t(k), float(double(m.rf(obj + 4 * std::uint32_t(k))) - double(m.rf(m.g(0x211f2c) + 4 * std::uint32_t(k)))));
  transform_mem(m, m.g(kOrigin), m.g(kRel), m.g(0x211e94));
  float rot[9], cam[9], mv[9];
  rotation_matrix(std::int32_t(m.r32(obj + 0xc)), std::int32_t(m.r32(obj + 0x10)), std::int32_t(m.r32(obj + 0x14)), rot);
  write_floats(m, obj + 0x1c, rot, 9);
  read_matrix(m, m.g(0x211e94), cam);
  multiply(mv, rot, cam);
  write_floats(m, m.g(kMatrix), mv, 9);
  float cpos[3], opos[3];
  m.rfv(m.g(0x211f2c), cpos, 3);
  m.rfv(obj, opos, 3);
  const float dist = distance(cpos, opos);
  m.wf(m.g(0x236970), dist);
  // enhanced drawing: which object the polygons below belong to (no effect on the drawing itself)
  if (GpuCapture* cap = GpuCapture::active) cap->begin_object(m, obj);
  std::uint32_t lod = m.r32(obj + 0x18);
  if (m.r32(lod) != 0) {
    for (;;) {
      if (double(std::int32_t(m.r32(lod))) > double(dist)) {
        const std::uint32_t list = m.r32(lod + 8);
        if (list) {
          float half[3], centre[3], h[3];
          m.rfv(list + 0x10, h, 3);
          transform(half, h, mv);
          m.rfv(m.g(kOrigin), centre, 3);
          const View3D v = view_of(m);
          if (box_in_view(centre, half, v.left_slope, v.right_slope, v.top_slope, v.bottom_slope))
            render_submeshes(m, host, list, m.r32(lod + 4));
          break;
        }
      }
      lod += 0x34;
      if (m.r32(lod) == 0) break;
    }
  }
  if (GpuCapture* cap = GpuCapture::active) cap->end_object(m);
  m.w32(m.g(0x1888a8), 0);  // 0xc8670
}

}  // namespace afu::space
