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

}  // namespace afu::space
