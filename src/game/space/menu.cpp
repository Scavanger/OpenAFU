// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/menu.h"

#include "afu/space/gfx.h"
#include "afu/space/lists.h"

namespace afu::space {
namespace {

std::uint32_t groups(Mem& m) { return m.r32(m.g(0x2113cc)); }

void free_block(Mem& m, Fallback& fallback, std::uint32_t p, std::uint32_t file, std::uint32_t line) {
  fallback.call(0x27714, {p, m.g(file), line});  // Free
}

// 0x96d18: the group whose record is `record`.
std::uint32_t group_of(Mem& m, std::uint32_t record) {
  for (std::uint32_t n = groups(m); n != 0; n = m.r32(n + 8))
    if (m.r32(m.r32(n) + 8) == record) return m.r32(n);
  return 0;
}

bool tactical_view(Mem& m) { return m.r32(m.g(0x210e18)) == 4 && m.r32(m.g(0x167744)) == 7; }

}  // namespace

// 0x97260: the seven menu buttons from the shown rows.
void menu_set_buttons(Mem& m, Fallback& fallback) {
  const std::uint32_t screen = m.r32(m.g(0x1896a4));
  const std::uint32_t pictures = m.r32(screen + 0xc);
  std::uint32_t lit = 0;
  auto plain = [&](std::uint32_t b) {
    m.w32(b + 0x38, m.r32(pictures + 0x1c0));
    m.w32(b + 0x3c, m.r32(pictures + 0x1bc));
    m.w32(b + 0x4c, 0);
    m.w32(b + 0x40, 0);
  };
  for (std::uint32_t i = 0; i < 7; ++i) {
    const std::uint32_t b = m.r32(m.r32(screen + 0x58) + (i + 0x1e) * 0x54 + 0x20);
    std::uint32_t n = m.r32(m.g(0x2113d0));  // 0x2b68e: the row
    for (std::int32_t k = 0; k < std::int32_t(i + m.r32(m.g(0x2113d4))) && n != 0; ++k) n = m.r32(n + 8);
    if (n != 0 && b != 0) {
      const std::uint32_t item = m.r32(n);
      // The error case leaves the two locals as they were (initially uninitialised); no valid menu has it.
      std::uint32_t count = 0, text = 0;
      const std::uint32_t kind = m.r32(item);
      if (kind == 2) {
        const std::uint32_t r = m.r32(item + 8);
        count = m.r32(r + 0xc);
        text = r + 0x10;
        m.w32(b + 0x48, 0);
        const std::uint32_t o = m.r32(item + 4) != 0 ? 0x1b0 : 0x1b8;
        m.w32(b + 0x38, m.r32(pictures + o));
        m.w32(b + 0x3c, m.r32(pictures + o - 4));
        m.w32(b + 0x44, 0xffffffff);
      } else if (kind == 1) {
        const std::uint32_t r = m.r32(item + 8);
        count = m.r32(r + 0xc);
        text = r + 0x10;
        m.w32(b + 0x48, 1);
        m.w32(b + 0x38, m.r32(pictures + 0x1c0));
        m.w32(b + 0x3c, m.r32(pictures + 0x1bc));
        m.w32(b + 0x44, i);
      } else {
        fallback.call(0x27eac, {m.g(0xfd37e), m.g(0xfd366), m.g(0xfd354), 0x228});  // "ERROR: %s FILE: %s LINE: %d"
      }
      if (std::int32_t(count) > 0) {
        m.w32(b + 0x4c, text);
        m.w32(b + 0x40, item);
      } else {
        plain(b);
      }
    } else if (b != 0) {
      plain(b);
    }
    if (tactical_view(m)) draw_caption_button(m, b);  // 0x31649
    if (m.r8(b + 1) != 0) lit = b;
  }
  if (tactical_view(m) && lit != 0) draw_caption_button(m, lit);
}

void menu_rebuild(Mem& m, Fallback& fallback) {
  list_free_all(m, fallback, m.r32(m.g(0x2113d0)), 0);
  m.w32(m.g(0x2113d0), 0);
  if (groups(m) == 0) return;
  for (std::uint32_t n = groups(m); n != 0; n = m.r32(n + 8)) {
    const std::uint32_t g = m.r32(n);
    m.w32(m.g(0x2113d0), list_push_back(m, fallback, m.r32(m.g(0x2113d0)), g));
    if (m.r32(g + 4) != 0)
      for (std::uint32_t e = m.r32(g + 0xc); e != 0; e = m.r32(e + 8))
        m.w32(m.g(0x2113d0), list_push_back(m, fallback, m.r32(m.g(0x2113d0)), m.r32(e)));
  }
  menu_set_buttons(m, fallback);
}

void menu_add_group(Mem& m, Fallback& fallback, std::uint32_t record) {
  const std::uint32_t g = fallback.call(0x276ec, {0x10, m.g(0xfd33d), m.g(0xfd32b), 0x17a});  // AllocZeroed
  m.w32(g + 8, record);
  m.w32(g + 4, 0);
  m.w32(g + 0xc, 0);
  m.w32(g, 2);
  m.w32(m.g(0x2113cc), list_push_back(m, fallback, groups(m), g));
  m.w32(m.g(0x2113c8), g);
  menu_rebuild(m, fallback);
}

void menu_end_group(Mem& m, Fallback& fallback, std::uint32_t key, std::uint32_t esp) {
  if (groups(m) == 0) return;
  std::uint32_t g = 0;
  bool found = false;
  for (std::uint32_t n = groups(m); n != 0; n = m.r32(n + 8))
    if (m.r32(m.r32(m.r32(n) + 8) + 4) == key) {
      g = m.r32(n);
      found = true;
      break;
    }
  if (!found) g = m.r32(esp - 0x18);
  if (g != 0) {
    m.w32(m.g(0x2113cc), list_remove(m, fallback, groups(m), g));
    list_free_all(m, fallback, m.r32(g + 0xc), m.g(0x27714));
    free_block(m, fallback, g, 0xfd342, 0x1ab);
  }
  if (m.r32(m.g(0x2113c8)) == g)
    for (std::uint32_t n = groups(m); n != 0; n = m.r32(n + 8)) m.w32(m.g(0x2113c8), m.r32(n));
  menu_rebuild(m, fallback);
}

void menu_add_entry(Mem& m, Fallback& fallback, std::uint32_t record) {
  const std::uint32_t cur = m.r32(m.g(0x2113c8));
  if (cur == 0) {
    fallback.call(0x27eac, {m.g(0xfd2e3), m.g(0xfd2b2), m.g(0xfd2a0), 0x12d});  // "ERROR: %s FILE: %s LINE: %d"
    return;
  }
  const std::uint32_t e = fallback.call(0x276ec, {0x10, m.g(0xfd312), m.g(0xfd300), 0x131});  // AllocZeroed
  m.w32(e, 1);
  m.w32(e + 8, record);
  m.w32(e + 4, 0);
  m.w32(e + 0xc, 0);
  m.w32(cur + 0xc, list_push_back(m, fallback, m.r32(cur + 0xc), e));
  menu_rebuild(m, fallback);
}

void menu_remove_entry(Mem& m, Fallback& fallback, std::uint32_t record) {
  if (groups(m) == 0) return;
  std::uint32_t found = 0, g = 0;
  for (std::uint32_t n = groups(m); n != 0 && found == 0; n = m.r32(n + 8)) {
    g = m.r32(n);
    // The original compares the group's record, not the entry's, once per entry: it finds (and
    // then frees, leaving it listed) a group of that record that has entries.
    for (std::uint32_t e = m.r32(g + 0xc); e != 0 && found == 0; e = m.r32(e + 8))
      if (m.r32(g + 8) == record) found = g;
  }
  if (found != 0) {
    m.w32(g + 0xc, list_remove(m, fallback, m.r32(g + 0xc), found));
    free_block(m, fallback, found, 0xfd319, 0x165);
  }
  menu_rebuild(m, fallback);
}

void menu_open_group(Mem& m, Fallback& fallback, std::uint32_t entry) {
  const std::uint32_t g = group_of(m, m.r32(entry + 8));
  if (g == 0) return;
  m.w32(g + 4, 1);
  menu_rebuild(m, fallback);
}

void menu_close_group(Mem& m, Fallback& fallback, std::uint32_t entry) {
  const std::uint32_t g = group_of(m, m.r32(entry + 8));
  if (g == 0) return;
  m.w32(g + 4, 0);
  m.w32(m.g(0x2113d4), 0);
  menu_rebuild(m, fallback);
}

}  // namespace afu::space
