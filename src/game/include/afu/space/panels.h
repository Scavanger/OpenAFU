// SPDX-License-Identifier: GPL-3.0-or-later
// Combat panel readouts (space/weapons.cpp, space/texture.cpp boundary).
#pragma once
#include <cstdint>

#include "afu/space/mem.h"
#include "afu/space/pipeline.h"

namespace afu::space {

// 0x86fac: the two weapon readouts of the panel ([0x1896a4] +0x88: widgets at +0x120 and
// +0x150, each showing its system's +0x30). Drawn (`shown` 1): a widget whose value changed
// is redrawn (3228c), the number printed ("%d", b0b03) and drawn (328f5) in its box; else the
// values only. UI library calls are the original's (fallback).
void weapon_readouts(Mem& m, Fallback& fallback, std::int32_t shown);
// 0x88919: the six system gauges ([0x1896a4] +0x88, 0x30 bytes each: +0 percent, +0x2c system)
// with their labels ([0x1896a4] +0x84, from item 10). `reset`: set all (and print); else only
// the changed ones, redrawn (318a5 label, 3228c gauge).
void system_gauges(Mem& m, Fallback& fallback, bool reset);

}  // namespace afu::space
