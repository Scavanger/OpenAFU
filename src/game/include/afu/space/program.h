// SPDX-License-Identifier: GPL-3.0-or-later
// The game program (STTNG.OVL) as the native combat needs it. Combat was ported from the English 1.01a
// program and keeps that program's globals at 1.01a's addresses (the arena, host.h). Other releases put
// the same globals elsewhere, so a known other release is rebuilt into 1.01a's layout before the battle
// (its own contents, moved; see program_map_early.inc). An unknown release stops with a message.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "afu/le_image.h"

namespace afu::space {

// Which release `file` is, for the log: "1.01a", "earlier release (moved to 1.01a's layout)", or
// "unknown (N bytes)".
std::string program_release(const std::vector<std::uint8_t>& file);

// The program loaded at `shift`, in 1.01a's layout. Throws std::runtime_error with a message for the
// player when the release is not one combat knows.
LeImage combat_program(const std::vector<std::uint8_t>& file, std::uint32_t shift);

}  // namespace afu::space
