// SPDX-License-Identifier: GPL-3.0-or-later
// The tactics panel's menu (0x96d18..0x97544): groups the ships' tactics scripts open (list 0x2113cc,
// the group being filled 0x2113c8), their entries, and the seven menu buttons (0x1e..0x24 of the
// space screen's button list) showing the open groups and their entries from row 0x2113d4.
// Group and entry records (0x10 bytes): +0 kind (2 group, 1 entry), +4 open, +8 the script's record
// (a group's key at its +4), +0xc a group's entries.
#pragma once

#include <cstdint>

#include "afu/space/mem.h"
#include "afu/space/pipeline.h"

namespace afu::space {

// 0x9705a(record): a new group, the one being filled.
void menu_add_group(Mem& m, Fallback& fallback, std::uint32_t record);
// 0x970d5(key): the group of that key removed with its entries; the group being filled becomes the
// last one if it was. `esp` is the original's entry stack pointer: with no such group it uses its
// uninitialised local (esp - 0x18) as the group.
void menu_end_group(Mem& m, Fallback& fallback, std::uint32_t key, std::uint32_t esp);
// 0x96eea(record): an entry for the group being filled (none: a MonoPrint).
void menu_add_entry(Mem& m, Fallback& fallback, std::uint32_t record);
// 0x96f8d(record): meant to remove the entry of that record; as written it frees the group of that
// record (if it has entries), which stays in the group list.
void menu_remove_entry(Mem& m, Fallback& fallback, std::uint32_t record);
// 0x96e6e / 0x96ea7(entry): the group of that record opened / closed (closing scrolls to row 0).
void menu_open_group(Mem& m, Fallback& fallback, std::uint32_t entry);
void menu_close_group(Mem& m, Fallback& fallback, std::uint32_t entry);
// 0x97260: the seven menu buttons from the shown rows (list 0x2113d0 from row 0x2113d4).
void menu_set_buttons(Mem& m, Fallback& fallback);
// 0x971aa: the shown rows (list 0x2113d0) rebuilt and the buttons set (0x97260).
void menu_rebuild(Mem& m, Fallback& fallback);

}  // namespace afu::space
