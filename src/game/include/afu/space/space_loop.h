// SPDX-License-Identifier: GPL-3.0-or-later
// The tactical screen's main loop (0x827c4, space/space.cpp).
#pragma once
#include <cstdint>

#include "afu/space/mem.h"
#include "afu/space/pipeline.h"

namespace afu::space {

// One pass of the main loop's frame (0x82915 back to itself; 0x82c57 when leaving): dt from the
// clock (1..0x123 ticks, [0x210e00] = dt / [0xfb7a2]), the view cleared, stars, the 3D frame,
// the camera, every ship's frame, the enemy's escape beyond [0xfb7a6], wrecks; then (unless
// leaving) torpedoes, low-detail doubling (bdc60), the panels and readouts by view mode, the
// screen flush (2769f), a pending palette, the input (until it says done), the debug screen
// (30846), self-destruct at its time and the sound service (756a4). `ebp`: the original's frame
// (its locals: -0x4 input done, -0xc running, -0x14 button list, and the temporaries the
// original keeps there); the stack pointer at the loop head is ebp − 0x30.
void space_frame(Mem& m, Fallback& fallback, std::uint32_t ebp);
// 0x833f1: the panel area (0x7d, 0x12e)..(0x1dd, 0x1da) cleared and marked dirty.
void clear_panel_area(Mem& m);
// 0x827c4..0x82859: the loop's start: its locals (running), the view mode kept in 0..5 (else 3),
// not leaving, panel lights on, the bridge sound (74bb4 "ENTERPRI.RAC"), 27a54 / 27af4. `esp`:
// the entry esp (the frame is esp − 0x10).
void space_start(Mem& m, Fallback& fallback, std::uint32_t esp);
// 0x82859..0x82915: a view mode's panel: its button list (+0x14 + mode × 0x10 of [0x1896a4]),
// the mode buttons (2891e) with this one lit, the panel area cleared (833f1), the torpedo
// spread shown in mode 1, the panel drawn (31144), the frame clock started.
void space_panel(Mem& m, Fallback& fallback, std::uint32_t ebp);
// 0x82c57..: after the frame loop: the target panel forgotten (91ebb 0x10), red alert off when
// the player is alone, and when leaving the screen the leaving (22ce4) with the reason
// [0x210ae8] kept for the return (local -0x18); returns 1 when leaving.
bool space_leave(Mem& m, Fallback& fallback, std::uint32_t ebp);
// 0x827c4 whole: the start, then each view mode's panel and its frames until the input is done,
// the screen is told to close (0x210e04) or the battle is left (0x210df8); the leaving reason.
std::uint32_t space_battle(Mem& m, Fallback& fallback, std::uint32_t esp);
// 0x827c4: the whole loop, as the original runs it (returns [0x210ae8]).
std::uint32_t space_loop(Mem& m, Fallback& fallback, std::uint32_t esp);

}  // namespace afu::space
