// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/render3d.h"

#include "afu/space/math3d.h"

namespace afu::space {

void transform_vertices(const View3D& view, Pipeline3D& p, std::int32_t count, const float* model) {
  if (count < 0) {
    count = -count;
    inverse_rotation_matrix(0, 0, p.roll, p.matrix);
  }
  for (std::int32_t i = 0; i < count; ++i, model += 3) {
    if (!p.used[i]) continue;
    ProjVertex& v = p.verts[i];
    float out[3];
    transform(out, model, p.matrix);
    v.x = float(double(p.origin[0]) + double(out[0]));
    v.y = float(double(p.origin[1]) + double(out[1]));
    v.z = float(double(p.origin[2]) + double(out[2]));
    project_vertex(view, v);
  }
}

std::int32_t face_visibility(Pipeline3D& p, const FaceSet& f) {
  if (f.corners != 2 && f.corners != 3) return 0;
  const int corners = f.corners == 2 ? 3 : 4;
  const std::int16_t* q = f.faces;
  const float* n = f.normals;
  for (std::int32_t i = 0; i < f.count; ++i, n += 3, q += 1 + corners) {
    const double dot = (double(n[1]) * double(p.eye[1]) + double(n[0]) * double(p.eye[0])) + double(n[2]) * double(p.eye[2]);
    const bool facing = !(dot >= double(f.plane[i]));  // (unordered counts as facing, as the fcomp/jae)
    std::uint8_t v;
    if (f.vertex_count < 0) v = facing ? 1 : 2;
    else v = facing ? 1 : (q[0] & 0x8000) ? 2 : 0;
    p.face_vis[i] = v;
    if (v)
      for (int k = 1; k <= corners; ++k) ++p.used[q[k]];
  }
  return f.count;
}

}  // namespace afu::space
