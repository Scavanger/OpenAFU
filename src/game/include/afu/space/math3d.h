// SPDX-License-Identifier: GPL-3.0-or-later
// The 3D library's vector and matrix routines (0xb8004..0xb85fa, 0xc86c0, 0xc8670). Matrices are 9
// floats (row-major), vectors 3 floats. They work on pointers in the original's way: every result is
// stored before the next is computed, so an output that overlaps an input behaves as there.
// Arithmetic follows the x87 code (products and sums in double, rounded to float when stored).
#pragma once
#include <cstdint>

namespace afu::space {

// 0xb8004: the two table values for an angle in 1/0x4000 turns (a: sine, b: cosine), as floats.
void sin_cos(float* a, float* b, std::int32_t angle);
// 0xb81ec: the distance between two points.
float distance(const float* p, const float* q);
// 0xb82c0: the rotation matrix of three angles.
void rotation_matrix(std::int32_t a0, std::int32_t a1, std::int32_t a2, float* m);
// 0xb83b8: the inverse rotation matrix of three angles (angles negated, the other order).
void inverse_rotation_matrix(std::int32_t a0, std::int32_t a1, std::int32_t a2, float* m);
// 0xb84b8: out = v · m.
void transform(float* out, const float* v, const float* m);
// 0xb8510: out = a · m.
void multiply(float* out, const float* a, const float* m);
// 0xb8228: the length of a vector.
float length(const float* v);
// 0xb8250: out = v / |v| (a zero vector is copied as it is).
void normalize(const float* v, float* out);
// 0xbdbd0: the light on a face with this normal, 16.16 (0x10000 with no lights; at most 0x20000).
struct Light {
  float direction[3];  // +0x10 of the original's 0x1c-byte light
};
std::int32_t light_level(const float* normal, const Light* lights, std::int32_t count, float ambient);
// The x87 conversion with truncation (0xb6dca then fistp): out of range gives 0x80000000.
std::int32_t truncate_to_int(double x);
// 0xb7f60: the angle (1/0x4000 turns) whose tangent is a/b, for a, b >= 0, by the original's
// table-free approximation; 0xb80bc: the full-circle angle of (a, b).
std::int32_t angle_first_octants(float a, float b);
std::int32_t angle_of(float a, float b);
// 0xb8190: a vector of a length along two angles: (A0·(d·B1), (d·B1)·B0, A1·d), A/B = sin_cos outputs.
void vector_along(float* out, float length, std::int32_t a0, std::int32_t a1);
// 0xb884c: the side of a plane through the origin (normal n) a point is on: -1, 0 or 1 (the sum
// of products in double; NaN counts as 1).
int plane_side(const float* n, const float* p);
// 0xc86c0: a sphere-ish box (centre c, half sizes h) touches the view (the four slopes); 1 or 0.
int box_in_view(const float* c, const float* h, double left, double right, double top, double bottom);

}  // namespace afu::space
