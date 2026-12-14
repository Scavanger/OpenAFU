// SPDX-License-Identifier: GPL-3.0-or-later
// The combat options screen, F1 in combat (module space/help.cpp, 0x97e30..0x9a386): the sixteen
// flight keys (bindings 0x211404, kept at 0x211444 while the screen is open; their key codes and
// names in the table 0x1680f4 / 0x16821c, the actions' names at 0x168344) which can be reassigned,
// switches for Stars (0x168384, the inverse of 0x210e48), Resolution 1x / 2x (0x211488, the 3D
// library's detail level 0x210e08) and Radar (0x211484, 0x167f91), the rendering detail High /
// Medium / Low (0x168388; 0x21148c = 0 / 0x3000 / 0x3800, the render objects' +0x18 → +4 and
// 0x211388: Gouraud shading and texture mapping on or off), the player's ship turning in a small
// view, and DEFAULT / CANCEL / USE; USE and DEFAULT write savegame\options.dat (0x9a277). The
// screen's sounds: 0x211498 (WARNINGC.MAC, loaded for the screen), 0x21149c, 0x2114a0; their
// timers 0x2113e8. The game clock is put back when the screen closes, so the battle stands still.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "afu/space/mem.h"
#include "afu/space/pipeline.h"

namespace afu::space {

// 0x97e30: the screen, if the tactics run (0x210d95). `esp` is the original's entry stack pointer.
void help_screen(Mem& m, Fallback& fallback, std::uint32_t esp);
// 0x98042: the screen drawn (final.spr as a window, the key table, the ship's view set up).
void help_open(Mem& m, Fallback& fallback);
// 0x98384: the screen's loop until DEFAULT, CANCEL, USE or Esc.
void help_loop(Mem& m, Fallback& fallback, std::uint32_t esp);
// 0x996e9: the space screen's view and frame back.
void help_close(Mem& m, Fallback& fallback);
// 0x97fec(key): the key's name from the table (0 if not there).
std::uint32_t help_key_name(Mem& m, std::uint32_t key);
// 0x98288: the sixteen rows of the key table, none lit, and the message line cleared.
void help_key_rows(Mem& m);
// 0x99555(row, key name, action name, lit): one row of the key table.
void help_key_row(Mem& m, std::int32_t row, std::uint32_t key_name, std::uint32_t action_name, bool lit);
// 0x99b33(row): a row shown in the error colours.
void help_key_row_error(Mem& m, std::int32_t row);
// 0x99a56: two actions on one key: both rows in the error colours and the message; true then.
bool help_duplicates(Mem& m, Fallback& fallback);
// 0x99f74(y0, y1, on, left text, right text): a two-way switch, its chosen half lit.
void help_switch(Mem& m, std::int32_t y0, std::int32_t y1, std::uint32_t on, std::uint32_t left, std::uint32_t right);
// 0x9a0cc: the two lines under the rendering detail (Gouraud shading, texture mapping).
void help_detail_lines(Mem& m);
// 0x9a1f3(n): the screen's sound n (0 error, 1 click, 2 leave), at most every 0x48 clock units.
void help_sound(Mem& m, Fallback& fallback, std::uint32_t n);
// 0x99c17(mouse): a press on the switches or on the rendering detail.
void help_switch_press(Mem& m, Fallback& fallback, std::uint32_t mouse);
// 0x9980f(mouse): a press on DEFAULT, CANCEL or USE; true when the screen closes.
bool help_button_press(Mem& m, Fallback& fallback, std::uint32_t mouse, std::uint32_t esp);
// 0x9a277: savegame\options.dat written (magic, 0x211488, 0x168384, 0x21148c, 0x211484, the keys,
// magic); a failure is a MonoPrint.
void help_save_options(Mem& m, Fallback& fallback, std::uint32_t esp);

// Enhanced drawing's F1 (not in the original): OpenAFU's own options menu, drawn by the platform over
// the paused battle, with the original screen's settings and keys. A change takes effect at once as
// the original's USE does it, and is saved to savegame\options.dat (0x9a277).
struct CombatSettings {
  int detail = 0;  // the rendering detail: 0 High, 1 Medium, 2 Low (0x168388; 0 / 0x3000 / 0x3800)
  bool stars = true;        // 0x168384 (0x210e48 = 0)
  bool radar = true;        // 0x211484, 0x167f91
  bool half_size = false;   // Resolution 2x: 0x211488, 0x210e08 (the 3D at half size, doubled)
  std::array<std::uint32_t, 16> keys{};  // the flight keys, 0x211404 (key codes: scan code << 8)
  bool operator==(const CombatSettings&) const = default;
};
// What the menu shows besides the settings, read from the program when it opens.
struct CombatOptionsInfo {
  std::array<std::string, 16> actions;  // "Pitch Down", ... (0x168344)
  std::vector<std::pair<std::uint32_t, std::string>> keys;  // the keys that can be given (0x1680f4 / 0x16821c)
  std::array<std::uint32_t, 16> default_keys{};  // DEFAULT's keys (the table's first sixteen)
};
CombatSettings read_combat_settings(Mem& m);
CombatOptionsInfo read_combat_options_info(Mem& m);
// The settings made the game's, as USE does (every ship's detail, the switches, the keys), and saved.
void apply_combat_settings(Mem& m, Fallback& fallback, const CombatSettings& s, std::uint32_t esp);
// The menu, in place of 0x97e30: every sound stopped (as the original's screen does), then `frame` once
// per frame with the settings (it changes them as the player does; false when the menu closes), each
// change applied; the clock put back at the end, so the battle stands still.
using OptionsFrame = std::function<bool(const CombatOptionsInfo&, CombatSettings&)>;
void options_menu(Mem& m, Fallback& fallback, std::uint32_t esp, const OptionsFrame& frame);

}  // namespace afu::space
