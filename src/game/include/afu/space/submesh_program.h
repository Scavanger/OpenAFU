// SPDX-License-Identifier: GPL-3.0-or-later
// The submesh visibility programs of 3D models (0xc7d84, 3d library).
#pragma once
#include <cstdint>

#include "afu/space/mem.h"

namespace afu::space {

// 0xc7d84: runs a model's submesh program. `record`: +0 the hidden flags (a byte per submesh),
// +4 the variables (8 bytes each, the value at +4), +8 the program, +0xc the program used when
// `restore` is set (then the variables saved at 0x260644, [0x1888a8] pairs of index and value,
// are put back first). A program is 8-byte instructions (opcode, operand) up to 0x904; values
// go on a stack of (type, value) pairs at 0x260964: 2000 / 0x7d1 an int / float variable,
// 0x834 / 0x835 an int / float constant (pushed as they are). 0x898..0x89d compare the top two
// (<, <=, >, >=, ==, !=: the comparison true skips the next instruction), 0x8fc negates the top
// (a variable in place), 0x8fd..0x900 + − × ÷ the top two (into the variable when the first is
// one), 0x901 assigns, 0x902 hides the submeshes whose numbers are the top `operand` entries,
// 0x903 jumps `operand` instructions. Ends with [0x1888a8] = 0 and [0x1888a4] = the stack depth.
void run_submesh_program(Mem& m, std::uint32_t record, bool restore);

}  // namespace afu::space
