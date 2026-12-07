// SPDX-License-Identifier: GPL-3.0-or-later
// The status display beside the tactical view (space/scanner.cpp, space/shields.cpp boundary).
#pragma once
#include <cstdint>

#include "afu/space/mem.h"
#include "afu/space/pipeline.h"

namespace afu::space {

// 0xb7f00: an angle in 1/0x4000 turns in degrees (× 360/0x4000).
float degrees(Mem& m, std::int32_t angle);
// 0x92f63: a text box (x0, y0, x1, y1 at `box`) cleared to `colour`, the text (if any) drawn
// (33e04, fallback), its rows marked dirty.
void text_box(Mem& m, Fallback& fallback, std::uint32_t box, std::uint32_t text, std::uint32_t colour);
// 0x92ec0: the same with a number printed into the box's buffer (+0x10, "%d").
void number_box(Mem& m, Fallback& fallback, std::uint32_t box, std::int32_t value, std::uint32_t colour);
// 0x92fe9: which shield of the player's ship faces the target (8aac1, fallback); the shield
// lights ([0x1896a4] +0x94, 8 × 0x40) set: 2 all, 0 for the facing ones.
std::uint32_t shield_facing(Mem& m, Fallback& fallback);
// 0x9268d: the status display: shield lights (none without a target; 1 for damaged shields
// when [0x167eec]), the facing shield's name and strength ("%4.2f" MW), the player's two angles
// in degrees and its speed ("%.2f" c). `buffer`: 52 bytes for the printed numbers (the
// original's stack). UI library calls are the original's (fallback).
void scanner_status(Mem& m, Fallback& fallback, std::uint32_t buffer);

// 0x91ebb: the target panel's readout (view mode 2: `mode` 0, the player's ship; mode 5: 1, the
// enemy; 0x10: forget the shown ship). Without a ship to show (or its engineering, or the enemy
// hidden / dying / the player's ship gone) the panel's palette (0x21134c, 11 × 3) is cleared and
// uploaded (b2829 into 0x20f9c7, 148f8). Otherwise: its systems' readings (91889 / 91aa7 into
// the original's frame), its name; for the enemy also the system facing us (93538) with its
// power ("Pwr: %3.2f MW"); with the other ship: the distance ("%d" Km), the two angles ("%3d"
// MK), the closing speed ("%1.2f", negative when the other is in front) and its speed ("%.2f" c),
// 933cd and 92cc3; then the palette from the readings (× 31, +0x1f when not 0), uploaded when it
// changed. `esp`: the original's entry esp.
void target_display(Mem& m, Fallback& fallback, std::uint32_t mode, std::uint32_t esp);

// 0x91368: a ship becomes the player's target (unless none, hidden or without engineering):
// the target panel ([0x1896a4] +0x98, [0x211374] / [0x211378]) shows it and the player's ship,
// its picture by the ship's class (+0x18), the computer says which (75217 / 75383 voice) and in
// view mode 5 the panel is redrawn (3143f). The original's calls stay for sound and UI.
void select_target(Mem& m, Fallback& fallback, std::uint32_t ship);

// 0x92bc8: a line into a ship class's message log ([0x211370] + class × 0x30c: 15 lines of
// 0x33 bytes, +0x304 next, +0x308 oldest; made by 92b4e, fallback, when missing) unless that
// log is muted ([0x21137c] bit). The text is copied as strncpy 0x32 (b2daa).
void log_message(Mem& m, Fallback& fallback, std::uint32_t log, std::uint32_t text);

}  // namespace afu::space
