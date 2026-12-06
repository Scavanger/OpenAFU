// SPDX-License-Identifier: GPL-3.0-or-later
// The engineering room (engineer/mech.cpp 0x6abeb / 0x6ad1a): eng00a.pic, the pages of eng01b.mrg
// pieces and the lib/win.cpp widgets they are made of (0x31144).
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "afu/bitmaps.h"
#include "afu/engineering/systems.h"
#include "afu/palette.h"
#include "afu/sprite/render.h"

namespace afu::engineering {

// A bar (table 0x161364, 0x30 bytes; two per unit: 2k repair, 2k + 1 power): a marker value (+0), a
// filled value (+4), as last drawn (+8, +0xc), its place (+0x10, +0x14), flags (+0x18), the picture
// (+0x28)
struct Bar {
  int marker = 0, level = 0;
  int drawn_marker = -1, drawn_level = -1;
  int x = 0, y = 0;
  int flags = 0;
  int picture = -1;  // eng01b.mrg index
  int unit = -1;     // the unit it shows
};

struct Screen {
  bool open = false;
  std::vector<IndexedBitmap> pieces;   // eng01b.mrg
  std::vector<std::uint8_t> background;
  std::array<Rgb, 256> palette{};      // eng00a.pic's
  sprite::Canvas canvas;
  int page = 0;                        // 0 POWER, 1 WEAPONS, 2 SHIELDS, 3 SENSORS, 4 OTHER
  std::array<Bar, 70> bars{};
  std::optional<Font> font0, font2;
  ShipSystems* ship = nullptr;         // the ship shown (0x1896a8)
  std::array<int, 3> total_drawn{-1, -1, -1};  // 0x164bd0: the Total Power values last drawn
  // the palette as the DAC holds it (6-bit, 0x20f6e8), cycled and changed while the room is open
  std::array<std::uint8_t, 768> dac{};
  bool palette_changed = false;
  std::int32_t cycle_at = 0;            // local_44: the next palette pass
  // the mouse
  int mouse_x = 0, mouse_y = 0;
  int drag = -1;                        // the bar being dragged (0x72440)
  // the info box (0x6d22c) and the unit part blinking on the diagram (0x71d68)
  bool info_shown = false;
  int info_unit = -1, info_value = 0, info_repair = 0;
  int blink_entry = 0;                  // local_34: palette entry (unit +0x2c), 0 none
  bool blink_on = false;                // local_38
  std::int32_t blink_at = 0;            // local_30
  int blink_saved = -1;                 // 0x164bcc
  std::array<std::uint8_t, 3> blink_colour{};
  std::int32_t clock = 0;               // the clock of the last pass
};

// Opens the room: eng00a.pic (256 colours), eng01b.mrg, the bars from the ship (0x70220), page 0 drawn
bool open_screen(Screen& s, const std::vector<std::uint8_t>& pic, const std::vector<std::uint8_t>& mrg,
                 const std::vector<std::uint8_t>* font0, const std::vector<std::uint8_t>* font2, ShipSystems& ship);
// 0x7205a: the Total Power box (drawn when its values changed)
void draw_total_power(Screen& s);
// one pass of the room's loop (0x6ad1a): the simulation, the Total Power box, the changed bars
void step(Screen& s, std::int32_t clock);
// 0x3287c + 0x31144: the page cleared and drawn whole
void draw_page(Screen& s);
// 0x733b0: the bars whose values changed drawn again
void draw_changed_bars(Screen& s);
// The mouse: moves (hover, dragging a bar), button down (tabs, starting a drag) and up (the buttons:
// 0 nothing, 1 BRIDGE, 2 TACTICAL, 3 DELEGATE toggled)
void mouse_move(Screen& s, int x, int y);
void mouse_down(Screen& s, int x, int y);
int mouse_up(Screen& s, int x, int y);
// a whole click (down and up): as mouse_up
int press(Screen& s, int x, int y);

}  // namespace afu::engineering
