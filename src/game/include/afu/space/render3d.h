// SPDX-License-Identifier: GPL-3.0-or-later
// The 3D library's object renderer state (globals around 0x211f44, 0x2132cc, 0x236964) and steps.
#pragma once
#include <cstdint>

#include "afu/space/view3d.h"

namespace afu::space {

constexpr int kMaxVertices = 0x1388;  // the size of the "vertex used" table at 0x211f44

// The renderer's working state for the object being drawn.
struct Pipeline3D {
  float matrix[9] = {};                     // 0x2132cc: model to view rotation
  float origin[3] = {};                     // 0x236974: the model's origin in view space
  std::int32_t roll = 0;                    // 0x211f24: the roll for billboards (negative vertex counts)
  std::uint8_t used[kMaxVertices] = {};     // 0x211f44: the vertex is used by a visible face
  ProjVertex verts[kMaxVertices] = {};      // 0x2132fc: the submesh's vertices in view space
  float eye[3] = {};                        // 0x236964: the camera in model space
  std::uint8_t face_vis[kMaxVertices] = {}; // 0x2355dc: per face 0 hidden, 1 facing, 2 back (drawn anyway)
};

// One submesh's faces as the model file stores them.
struct FaceSet {
  std::int32_t vertex_count = 0;   // +0 (negative: every face is kept, facing or not)
  std::int32_t count = 0;          // +4: faces
  std::uint32_t corners = 0;       // +8: 2 triangles, 3 quads (anything else: none drawn)
  const float* normals = nullptr;  // +0x24: 3 floats per face
  const float* plane = nullptr;    // +0x28: the plane distance per face
  const std::int16_t* faces = nullptr;  // +0x1c: per face a flag word (0x8000 two-sided) and the corners
};

// 0xbb74c: every used vertex of a submesh is rotated, moved to the origin and projected. A negative
// count means a billboard: the rotation is rebuilt from the roll alone first.
void transform_vertices(const View3D& view, Pipeline3D& p, std::int32_t count, const float* model);

// 0xbb938: which faces face the camera; the vertices of every face to draw are marked used (counted).
// Returns how many plane distances it went through (the original advances its pointer 0x2369b4).
std::int32_t face_visibility(Pipeline3D& p, const FaceSet& f);

}  // namespace afu::space
