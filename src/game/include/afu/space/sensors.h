// SPDX-License-Identifier: GPL-3.0-or-later
// The tactical sensor display (space/texture.cpp, space/flight.cpp boundary).
#pragma once
#include <cstdint>

#include "afu/space/mem.h"
#include "afu/space/pipeline.h"

namespace afu::space {

// 0x6fe95: how well the sensors work, in % (systems 8..12: working / whole); 0 for no record
// means the player's.
std::int32_t sensor_efficiency(Mem& m, std::uint32_t record);
// 0x8a4a4: the ships' last sensor marks (+0x711) erased (a mark: a line at +0x71c from
// +0x720 + [0x167b04] to +0x728 and a box of [0x167b04] around +0x71c, +0x720).
void erase_sensor_marks(Mem& m, std::uint32_t ships, std::uint32_t count);
// 0x897a2: the sensor grid for this frame: the marks erased, the panel cleared, the old floor
// lines (0x2110d0, 12 bytes each) drawn over, the grid scrolled by the player's motion since
// the last frame (0x2110b8) in steps of [0x167aec], its lines and the perspective floor drawn,
// the frame and the side lines, the rows marked dirty.
void sensor_grid(Mem& m, std::uint32_t ships, std::uint32_t count);

// 0x89c4b: each ship's place on the sensor display (+0x71c x, +0x720 y, +0x724, +0x728 floor y)
// from its position relative to the player's (0x2110b8), and whether it shows (+0x7a4): within
// range ([0x167ae8] / 2) on every axis, not hidden, and inside the panel.
void sensor_positions(Mem& m, std::uint32_t ships, std::uint32_t count);
// 0x8acd7: a ship's trail on the sensor display: its five old dots (+0x768) erased and redrawn
// from its position history (`history`, 12 bytes each; zero: none), then its heading line
// (+0x790: from the ship to 10 × speed ahead, at least 200) erased and redrawn.
void sensor_trail(Mem& m, std::uint32_t ship, std::uint32_t history, std::uint8_t colour);
// 0x89ef5: the ships on the sensor display: a filled box for the player's target (blinking
// between 0x85 and its colour every 0x48 ticks), an outlined box for the others, the floor line,
// trails (8acd7), the position history every 0x123 ticks.
void sensor_marks(Mem& m, std::uint32_t ships, std::uint32_t count);

// 0x8b3cc: the torpedoes on the sensor display: last frame's dots (0x210f28, x << 16 | y)
// erased, a dot (0xa4) for each torpedo in range and on the panel.
void sensor_torpedoes(Mem& m);

// 0x895f9: the sensor display for this frame. Every 0xb5e ticks the sensors' efficiency
// ([0x167ae0]: over 75 counts as 100, under 15 as 0) decides: under 40 the target box goes off
// (under 30 the weapons lock too, 794f3, fallback) and the player's ship is blind (0: +0x2a
// 0x80) or half blind (+0x2b 1); else all clear. The grid is drawn; the ships, trails and
// torpedoes when the sensors are clear, else on a random efficiency% of frames.
void sensor_display(Mem& m, Fallback& fallback);
// 0x8a5df / 0x8a7d2: the sensor display's range halved (`in`: step [0x167aec] above 4) or
// doubled (step under 0x40): the marks and grid erased when shown, the range, step and the four
// scales (0x167af0..) by 2 / 0.5 ([0x167b00]), the mark size (0x167b04) one less / more, every
// ship's trail and heading line erased (0x82) and cleared, the chase camera's distance
// ([0x167ee4]) ± 0.75.
void sensor_zoom(Mem& m, bool in);
// 0x9694c: the arrow at the view's edge toward the enemy ([[0x211380]+4]) when it is off to the
// side ([0x167f91] on): its bearing and elevation from the player's ship (inverse turn), and
// beyond ±0xa80 the left / right arrow (0x84 / 0x85) else the up / down one (0x82 / 0x87), placed
// where the line toward it meets the edge (6 pixels in), drawn (329bc) from [[0x1896a4]+0xc].
void target_arrow(Mem& m, Fallback& fallback);

}  // namespace afu::space
