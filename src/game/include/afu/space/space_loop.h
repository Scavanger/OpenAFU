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

}  // namespace afu::space
