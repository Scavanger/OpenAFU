// SPDX-License-Identifier: GPL-3.0-or-later
// Ship tactics in combat (engineer/ai.cpp and around).
#pragma once
#include <cstdint>

#include "afu/space/mem.h"
#include "afu/space/pipeline.h"

namespace afu::space {

// 0x77324: a ship's tactics for this frame (every ship but kind 6). Without a live target (or in
// mode 0x43) only its tactics script (+0x550, 7d458) runs every 0x12 ticks. Otherwise, when its
// tactics time (+0x7d0) has come: the player's ship picks a better target; every 0x5af ticks
// (+0x7b8) it fires when nearer than 6500 (8743d) and, with the target ahead or behind, turns its
// weapons (85e1a) — the player's ship also sets the weapon spread display; by distance it
// closes in (course to the target, speed 1000) or hangs back (7865d / 785e7); every 0x5af ticks
// (+0x7b4) it decides: flee from a much stronger target, retreat (7831d), nuke (78137), follow
// its script, or close in (speed 700 beyond 15000). Not native yet (fallback): the steps named.
void ship_tactics(Mem& m, Fallback& fallback, std::uint32_t ship);

}  // namespace afu::space
