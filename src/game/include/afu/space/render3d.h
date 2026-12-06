// SPDX-License-Identifier: GPL-3.0-or-later
// The 3D library's object renderer (0xbb504..0xbbbe8, 0xbd9d4), working on the original's memory
// layout (see mem.h).
//
// Globals: 0x2132cc model to view matrix (9 floats); 0x2132fc projected vertices (0x1c bytes:
// sx sy depth x y z clip); 0x211f44 per vertex "used" counts; 0x2355dc per face visibility;
// 0x236964 camera in model space; 0x236974 model origin in view space; 0x23698c object minus camera;
// 0x236984 the object; 0x211f24 roll; 0x211f2c camera position; 0x211e94 camera matrix.
// Object: +0 position, +0xc..+0x14 angles, +0x18 detail levels (0x34 bytes: +0 up to distance,
// +4 flags, +8 submesh list), +0x1c matrix, +0x4c inverse matrix.
// Submesh list: +4 count (negative: ordered by the program at +0x28), +8 submeshes (0x2c each),
// +0xc materials, +0x28 hidden flags (or the ordering program).
#pragma once
#include <cstdint>

#include "afu/space/emit.h"
#include "afu/space/mem.h"
#include "afu/space/view3d.h"

namespace afu::space {

View3D view_of(Mem& m);
// 0xc87b8 on a vertex record in memory.
void project_at(Mem& m, const View3D& view, std::uint32_t vertex);
// 0xbb74c: the used vertices of a submesh rotated, moved to the origin and projected.
void transform_vertices(Mem& m, std::uint32_t mesh);
// 0xbb6c8: every vertex of a submesh, used or not.
void transform_all_vertices(Mem& m, std::uint32_t mesh);
// 0xbb938: which faces face the camera; marks the vertices of the faces to draw.
void face_visibility(Mem& m, std::uint32_t mesh);
// 0xbd9d4: the lights' directions in the object's own space.
void lights_for_object(Mem& m, std::uint32_t object);

class RenderHost : public EmitHost {
 public:
  // 0xc7d84(list, 1): runs the submesh ordering program (not native yet).
  virtual void order_submeshes(std::uint32_t list) = 0;
};

// 0xbb7ec: the submeshes of a list, in order.
void render_submeshes(Mem& m, RenderHost& host, std::uint32_t list, std::uint32_t flags);
// 0xbb504: an object at the detail level for its distance, if it is in view.
void render_object(Mem& m, RenderHost& host, std::uint32_t object);

}  // namespace afu::space
