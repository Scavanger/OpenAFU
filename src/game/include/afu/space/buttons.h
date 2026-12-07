// SPDX-License-Identifier: GPL-3.0-or-later
// The space screen's button, gauge and slider handlers (the widget records' handler pointers): HAIL,
// SELF DESTRUCT, RAISE SHIELDS, the weapons, the speeds, the tactics menu, the power presets.
#pragma once

#include <cstdint>

#include "afu/space/mem.h"
#include "afu/space/pipeline.h"

namespace afu::space {

// Runs the handler at original address `fn` with its argument (the widget's record); `esp` is the
// original's entry stack pointer (its locals lie below). Returns false for an address that is not one.
bool space_button(Mem& m, Fallback& fallback, std::uint32_t fn, std::uint32_t arg, std::uint32_t esp);

}  // namespace afu::space
