// SPDX-License-Identifier: GPL-3.0-or-later
// The screen library's widget builders (0x28834, 0x29621..0x2ab93): a panel (+4 its 0x54-byte
// widgets) gets one widget per record of a screen table hung off [0x1896a4], each with its kind
// (+0x1c), record (+0x20), rectangle (+4..+0x10), type name (+0x30) and handler (+0x38).
#pragma once

#include <cstdint>

#include "afu/space/mem.h"

namespace afu::space {

void panel_init(Mem& m, std::uint32_t panel);  // 0x28834
// The builders: (panel, first, last, &count) for ranges, (panel, i, &count) for one.
void add_sliders(Mem& m, std::uint32_t panel, std::uint32_t first, std::uint32_t last, std::uint32_t count);    // 0x29621
void add_labels(Mem& m, std::uint32_t panel, std::uint32_t first, std::uint32_t last, std::uint32_t count);     // 0x298dc
void add_hotspots(Mem& m, std::uint32_t panel, std::uint32_t first, std::uint32_t last, std::uint32_t count);   // 0x29a2e
void add_buttons(Mem& m, std::uint32_t panel, std::uint32_t first, std::uint32_t last, std::uint32_t count);    // 0x29b70
void add_toggles(Mem& m, std::uint32_t panel, std::uint32_t first, std::uint32_t last, std::uint32_t count);    // 0x29cde
void add_areas(Mem& m, std::uint32_t panel, std::uint32_t first, std::uint32_t last, std::uint32_t count);      // 0x29e6a
void add_area(Mem& m, std::uint32_t panel, std::uint32_t i, std::uint32_t count);                               // 0x29f96
void add_drop_areas(Mem& m, std::uint32_t panel, std::uint32_t first, std::uint32_t last, std::uint32_t count); // 0x2a0a1
void add_lists(Mem& m, std::uint32_t panel, std::uint32_t first, std::uint32_t last, std::uint32_t count);      // 0x2a2d8
void add_picture(Mem& m, std::uint32_t panel, std::uint32_t i, std::uint32_t count);                            // 0x2a479
void add_frame(Mem& m, std::uint32_t panel, std::uint32_t i, std::uint32_t count);                              // 0x2a6cf
void add_button(Mem& m, std::uint32_t panel, std::uint32_t i, std::uint32_t count);                             // 0x2a7cb
void add_meter(Mem& m, std::uint32_t panel, std::uint32_t i, std::uint32_t count);                              // 0x2aa87
// 0x2ab93(panel, first, last): widgets first..last chained in a ring through +0x44.
void ring_widgets(Mem& m, std::uint32_t panel, std::uint32_t first, std::uint32_t last);

}  // namespace afu::space
