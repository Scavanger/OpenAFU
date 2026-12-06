// SPDX-License-Identifier: GPL-3.0-or-later
// Object effects around rendering (space/fx.cpp).
#pragma once
#include <cstdint>

#include "afu/space/mem.h"
#include "afu/space/pipeline.h"

namespace afu::space {

// 0x7adc9: before an object is drawn: its texture swaps (+0x11c: count, then lists of "on"
// textures, "off" textures and the slots they go into) put the "on" ones in, and with a
// translucency (+0x110) its first +0x118 materials get it. No material: the original's fatal
// error (fallback).
void object_effects_on(Mem& m, Fallback& fallback, std::uint32_t object);
// 0x7acea: after: the "off" textures back, the materials' translucency cleared.
void object_effects_off(Mem& m, std::uint32_t object);

// 0x7c5af: an object's translucency effect ends (+0x7c0 = 0); with +0x29 bit 0x20 it starts
// fading back (+0x114 = -0x444) with sound 0x3f (75090, fallback).
void effect_ends(Mem& m, Fallback& fallback, std::uint32_t object);
// 0x7c78b: when the ship's effect time (+0x7c0) has come: it ends, and its first run of kind-7
// systems get random working parts 0..20.
void effect_timer(Mem& m, Fallback& fallback, std::uint32_t ship);

}  // namespace afu::space
