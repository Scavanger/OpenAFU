// SPDX-License-Identifier: GPL-3.0-or-later
// The program STTNG.OVL as it lies in memory once loaded: a DOS/4G bound executable (DOS stub, then
// a Linear Executable). Its objects (code and data) at their preferred addresses plus a shift, with
// the fixups applied. LE reference: "LX - Linear eXecutable Module Format Description" (IBM, 1992);
// the LE variant DOS/4G uses has the same header and fixup layout for what is used here.
#pragma once

#include <cstdint>
#include <vector>

namespace afu {

struct LeObject {
  std::uint32_t base = 0;  // with the shift
  std::uint32_t size = 0;
  bool code = false;
  std::vector<std::uint8_t> bytes;  // `size` bytes, fixups applied
};

struct LeImage {
  std::vector<LeObject> objects;
  std::uint32_t entry = 0;      // flat address of the program entry point
  std::uint32_t stack_top = 0;  // initial ESP
  std::size_t fixups = 0;
};

// Throws std::runtime_error on a file that is not such a program.
LeImage relocate_le(const std::vector<std::uint8_t>& file, std::uint32_t shift);

}  // namespace afu
