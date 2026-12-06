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
// 0xc86c0: a sphere-ish box (centre c, half sizes h) touches the view (the four slopes); 1 or 0.
int box_in_view(const float* c, const float* h, double left, double right, double top, double bottom);

}  // namespace afu::space
