// SPDX-License-Identifier: GPL-3.0-or-later
// The pause menu (main/adminmnu.cpp 0x1200d, 0x115fe and its window handlers 0x104bd..0x11e46):
// adminmnu.spr (picture set per state) with adminmnu.mrg buttons, the nine save slots
// (savegame.idx names), sound levels, text on/off. Esc opens it from the away screen (0x38b54).
#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "afu/away/load.h"
#include "afu/away/save_slots.h"
#include "afu/away/room.h"
#include "afu/bitmaps.h"
#include "afu/sprite/render.h"

namespace afu::away {

// What a click or key in the menu asks the game to do.
enum class MenuAction { None, Close, Load, Save, NewGame, Quit };

struct PauseMenu {
  // 0x189534: 0 main, 1 choosing a game to load, 2 chosen (loads), 3 choosing a slot to save (typing its
  // name), 4 sound levels, 5 new game asked, 6 quit asked
  int state = 0;
  int slot = 0;                                   // 0x18952c
  std::vector<std::string> names = std::vector<std::string>(9);  // original nine, extra saves, then a new row
  std::vector<int> numbers;
  bool extended = false;
  int first = 0;
  float wheel = 0;
  std::string draft;  // do not rename other slots while choosing where to save
  std::string header = "Game paused";             // 0x189530, drawn in (0xd8,0x15)-(0x178,0x25)
  bool pause = true;                              // opened from the game (SAVE and RESUME shown)
  bool away = true;                               // an away team exists: difficulty can't change
  int difficulty = 0;                             // 0x18955c
  bool text_on = true;                            // 0x102abc
  int effects_volume = 0x7fff, music_volume = 0x7fff;  // 0x102ac4, 0x102ac0
  int pressed = -1;                               // a button held down (its pressed picture)
  int flash = -1, flash_until = 0;                // YES / NO / CANCEL drawn lit for a moment
  std::array<std::uint8_t, 11> top{};             // 0x1894ec: the light strips
  std::array<std::uint8_t, 14> bottom{};          // 0x1894f8
  std::array<std::uint8_t, 11> shown_top{};       // as last drawn
  std::array<std::uint8_t, 14> shown_bottom{};
  std::int32_t light_due = 0;                     // 0x1894e8
  std::optional<Actor> sprite;
  std::vector<IndexedBitmap> pictures;            // adminmnu.mrg
  std::optional<Font> list_font, header_font;     // font2.fon (blue), font3.fon (grey)
  std::vector<std::string> play;                  // sounds the menu asks for (beep7/beep14/softbop.mac)
  bool sound_changed = false;                     // the volumes were set (0x18955a)
  bool text_changed = false;                      // 0x189535: the text setting changed
  MenuAction pending = MenuAction::None;          // done after the lit picture's 0.1 s (0x14804(1))
  int lit_picture = -1, lit_x = 0, lit_y = 0;     // the picture shown lit meanwhile
  std::int32_t pending_at = 0;
  int pressed_button = -1;                        // TEXT / DIFFICULTY / RESUME held down (their second picture)
};


// Opens the menu (0x1200d): index_file is savegame.idx (missing: "Save Game n" names).
bool open_pause_menu(PauseMenu& m, LoadedRoom& r, const std::vector<std::uint8_t>* index_file, bool pause, bool away,
                     std::int32_t clock);
void extend_slots(PauseMenu& m, const std::vector<ExtraSlot>& slots);
void scroll_slots(PauseMenu& m, float steps);
int slot_number(const PauseMenu& m);
void pause_menu_tick(PauseMenu& m, LoadedRoom& r, std::int32_t clock);
void pause_menu_draw(sprite::Canvas& c, PauseMenu& m, LoadedRoom& r);
MenuAction pause_menu_press(PauseMenu& m, LoadedRoom& r, int x, int y, std::int32_t clock);
MenuAction pause_menu_release(PauseMenu& m, int x, int y);
// The mouse moved with the button held: the sound levels follow it (0x1093f, event 1).
void set_volume_at(PauseMenu& m, int x, int y);
// Runs what waits for the lit picture's 0.1 s; returns it (Load, Save, NewGame, Quit, Close).
MenuAction pause_menu_service(PauseMenu& m, LoadedRoom& r, std::int32_t clock);
MenuAction pause_menu_key(PauseMenu& m, int ch);  // ASCII (8 backspace, 13 enter, 27 esc)
std::vector<std::uint8_t> pause_menu_index(const PauseMenu& m);  // savegame.idx (0x117 bytes)

}  // namespace afu::away
