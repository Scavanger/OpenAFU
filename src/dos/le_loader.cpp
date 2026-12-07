// SPDX-License-Identifier: GPL-3.0-or-later
// The relocation itself: afu/le_image.h.
#include "afu/dos/le_loader.h"

#include "afu/le_image.h"

namespace afu::dos {

LoadedProgram load_le(const std::vector<uint8_t>& d, machine::Memory& mem, uint32_t shift) {
  const LeImage img = relocate_le(d, shift);
  LoadedProgram prog;
  prog.shift = shift;
  for (const LeObject& ob : img.objects) {
    prog.objects.push_back({ob.base, ob.size, ob.code});
    mem.map(ob.base, ob.size);
    mem.write(ob.base, ob.bytes.data(), ob.bytes.size());
  }
  prog.entry = img.entry;
  prog.stack_top = img.stack_top;
  prog.fixups = img.fixups;
  return prog;
}

}  // namespace afu::dos
