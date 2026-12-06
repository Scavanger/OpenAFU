// SPDX-License-Identifier: GPL-3.0-or-later
// The star field behind combat (space/stars.cpp, 0x85356..0x85a71): 1500 stars (3 dwords: kind,
// x, y) at [0x210e4c] slide and turn with the camera; the camera of the previous frame is kept at
// 0x210e1c (0x2c bytes). The 3D view rectangle: 0x16838c left, 0x168390 top, 0x168394 right,
// 0x168398 bottom, 0x16839c width, 0x1683a0 height.
#pragma once
#include <cstdint>

#include "afu/space/mem.h"

namespace afu::space {

// 0x3508c: one pixel into the screen buffer (row table 0x150350), inside the clip rectangle.
// 0xb1b57: the C library's rand (seed at 0x1687f4).
std::uint32_t game_rand(Mem& m);
// 0x281dd Random(n): ((rand() & 0xff) · n + 0x80) >> 8, 0..n.
std::uint32_t random_below(Mem& m, std::uint32_t n);
// 0x34e62: a line (colour in the low byte) when both ends are inside the clip rectangle
// (0x159518..; 16-bit compares). Leaves the dword colour at 0x159526 and, for a sloped line,
// its steps at 0x15950c / 0x159510 and the counter word 0x159520 (0xffff at the end).
// Horizontal lines go through the span fill 0x35007 (end exclusive when longer than 3 pixels).
void draw_line(Mem& m, std::uint32_t x1, std::uint32_t y1, std::uint32_t x2, std::uint32_t y2, std::uint32_t colour);
void put_pixel(Mem& m, std::int32_t x, std::int32_t y, std::uint8_t colour);
// 0x14a94 ClearRows(x0, y0, x1, y1, value): rows of the back buffer (0x10534c, pitch 0x105340) filled.
void clear_rows(Mem& m, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1, std::uint8_t value);
// 0x345ba MarkDirtyRows(x0, y0, x1, y1): the rows' dirty spans (0x151380 / 0x152380) grow, 4-aligned.
void mark_dirty_rows(Mem& m, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1);
// 0x350ce VLine(x, y0, y1, colour) / 0x35106 HLine(y, x0, x1, colour), unclipped (16-bit counts).
void vline(Mem& m, std::uint32_t x, std::uint32_t y0, std::uint32_t y1, std::uint8_t colour);
void hline(Mem& m, std::uint32_t y, std::uint32_t x0, std::uint32_t x1, std::uint8_t colour);
// 0x8561c: one star of a kind (0 twinkles with rand()).
void draw_star(Mem& m, std::int32_t x, std::int32_t y, std::uint32_t kind);
// 0x853ab: the stars moved by the camera's turn and drawn.
void move_stars(Mem& m, std::uint32_t stars);
// 0x85952 / 0x858a6: the camera's turn since the previous frame, as three angles.
void turn_angles(Mem& m, std::uint32_t a, std::uint32_t b, std::uint32_t c, std::uint32_t matrix);
// The arithmetic of 0x85952 / 0x8e3f7: three angles of a turn matrix, measured with the vectors
// (256, 0, 0) and (0, 0, 256) kept at `vectors` (6 floats); the matrix is overwritten as there.
void angles_of_turn(Mem& m, float* matrix, std::uint32_t vectors, std::int32_t* out);
void camera_turn(Mem& m, std::uint32_t previous);
// 0x85356: the star field for this frame.
void update_stars(Mem& m);

}  // namespace afu::space
