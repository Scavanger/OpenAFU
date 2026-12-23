// SPDX-License-Identifier: GPL-3.0-or-later
// The combat options screen (F1 in combat), space/help.cpp 0x97e30..0x9a386, ported from the
// disassembly. Coordinates, colours and the order of every drawing call are the original's.
#include "afu/space/help.h"

#include "afu/space/camera3d.h"
#include "afu/space/fx.h"
#include "afu/space/gfx.h"
#include "afu/space/math3d.h"
#include "afu/space/raster.h"
#include "afu/space/render3d.h"
#include "afu/space/scanner.h"
#include "afu/space/setup.h"
#include "afu/space/sound.h"
#include "afu/space/stars.h"
#include "afu/space/ui.h"
#include "afu/space/viewport.h"

namespace afu::space {
namespace {

std::int32_t clock_now(Mem& m) { return std::int32_t(m.r32(m.g(0x159554))); }
std::int32_t gi(Mem& m, std::uint32_t a) { return std::int32_t(m.r32(m.g(a))); }
std::uint32_t ships(Mem& m) { return m.r32(m.g(0x211380)); }
std::uint32_t ship(Mem& m, std::uint32_t k) { return m.r32(ships(m) + 0x10 + 4 * k); }
// a ship's render object's +0x18 → +4: the detail threshold (0 / 0x3000 / 0x3800)
std::uint32_t detail_field(Mem& m, std::uint32_t k) { return m.r32(m.r32(ship(m, k) + 0xc4) + 0x18) + 4; }
std::uint32_t key_at(Mem& m, std::int32_t row) { return m.r32(m.g(0x211404) + 4 * std::uint32_t(row)); }
std::uint32_t action_name(Mem& m, std::int32_t row) { return m.r32(m.g(0x168344) + 4 * std::uint32_t(row)); }

// 0xb2829 memcpy within the program's data
void copy(Mem& m, std::uint32_t to, std::uint32_t from, std::uint32_t n) {
  for (std::uint32_t k = 0; k < n; ++k) m.w8(to + k, m.r8(from + k));
}

void three_lines(Mem& m) {  // the table's three column lines
  vline(m, 0x55, 0x74, 0x154, 0xaa);  // 0x350ce
  vline(m, 0xff, 0x74, 0x154, 0xaa);
  vline(m, 0x78, 0x74, 0x154, 0xaa);
}

void every_detail(Mem& m, std::uint32_t value) {
  for (std::uint32_t k = 0; k < m.r32(ships(m)); ++k) m.w32(detail_field(m, k), value);
}

// The view on the chosen ship: placed at the origin, turned by the angles, the camera below it by
// 1.2 × its size (+0x2c), looking straight ahead.
void aim_camera(Mem& m, std::uint32_t object, std::uint32_t vec, std::uint32_t a, std::uint32_t b, std::uint32_t c) {
  m.w32(vec + 8, 0);
  m.w32(vec + 4, 0);
  m.w32(vec, 0);
  place_object(m, object, vec);     // 0xbb658
  turn_object(m, object, a, b, c);  // 0xbb69c
  m.w32(vec, m.r32(object));
  const double size = double(m.rf(ship(m, m.r32(m.g(0x211494))) + 0x2c)) * m.rd(m.g(0xfd4bd));  // 1.2
  m.wf(vec + 4, float(double(m.rf(object + 4)) - size));
  m.w32(vec + 8, m.r32(object + 8));
  set_camera_position(m, vec);            // 0xb96b0
  set_camera_angles(m, 0, 0, 0, true);    // 0xb96f8
}

void lit_row(Mem& m, std::int32_t row) {
  if (const std::uint32_t name = help_key_name(m, key_at(m, row))) help_key_row(m, row, name, action_name(m, row), true);
}

}  // namespace

std::uint32_t help_key_name(Mem& m, std::uint32_t key) {
  for (std::uint32_t k = 0; k < 0x4a; ++k)
    if (m.r32(m.g(0x1680f4) + 4 * k) == key) return m.r32(m.g(0x16821c) + 4 * k);
  return 0;
}

void help_key_rows(Mem& m) {
  for (std::int32_t k = 0; k < 0x10; ++k) {
    const std::uint32_t name = help_key_name(m, key_at(m, k));
    if (name != 0) help_key_row(m, k, name, action_name(m, k), false);
  }
  three_lines(m);
  mark_dirty_rows(m, 0x55, 0x74, 0xff, 0x154);
  clear_rows(m, 0x57, 0x156, 0xff, 0x161, 0);
  mark_dirty_rows(m, 0x57, 0x156, 0xff, 0x161);
}

void help_key_row(Mem& m, std::int32_t row, std::uint32_t key_name, std::uint32_t action, bool lit) {
  const std::int32_t y = row * 0xe + 0x74, x = 0x78;
  if (lit) {
    clear_rows(m, 0x55, y, x - 1, y + 0xe, 0xac);
    clear_rows(m, x, y, x + 0x87, y + 0xe, 0xae);
    gfx_set_colours(m, 0xa9, 0xac);
    gfx_text(m, 0x5a, std::uint32_t(y + 3), key_name, 0x77);
    gfx_set_colours(m, 0xa8, 0xae);
    gfx_text(m, std::uint32_t(x + 5), std::uint32_t(y + 3), action, 0xfe);
  } else {
    clear_rows(m, 0x55, y, x - 1, y + 0xe, 0xa8);
    clear_rows(m, x, y, x + 0x87, y + 0xe, 0xa9);
    gfx_set_colours(m, 0xac, 0xa8);
    gfx_text(m, 0x5a, std::uint32_t(y + 3), key_name, 0x77);
    gfx_set_colours(m, 0xad, 0xa9);
    gfx_text(m, std::uint32_t(x + 5), std::uint32_t(y + 3), action, 0xfe);
  }
  hline(m, std::uint32_t(y), 0x55, 0xff, 0xaa);
  hline(m, std::uint32_t(y + 0xe), 0x55, 0xff, 0xaa);
}

void help_key_row_error(Mem& m, std::int32_t row) {
  const std::uint32_t name = help_key_name(m, key_at(m, row));
  const std::int32_t y = row * 0xe + 0x74, x = 0x78;
  clear_rows(m, 0x56, y + 1, x - 1, y + 0xd, 0xa2);
  clear_rows(m, x + 1, y + 1, x + 0x87, y + 0xd, 0xa7);
  gfx_set_colours(m, 0xa4, 0xa2);
  gfx_text(m, 0x5a, std::uint32_t(y + 3), name, 0x77);
  gfx_set_colours(m, 0xa2, 0xa7);
  gfx_text(m, std::uint32_t(x + 5), std::uint32_t(y + 3), action_name(m, row), 0xfe);
}

bool help_duplicates(Mem& m, Fallback& fallback) {
  std::int32_t found = -1, i = 0, j = 0;
  for (i = 0; i < 0xf; ++i) {
    for (j = i + 1; j < 0x10; ++j)
      if (key_at(m, j) == key_at(m, i)) {
        found = j;
        break;
      }
    if (found != -1) break;
  }
  if (found == -1) return false;
  help_sound(m, fallback, 0);
  help_key_row_error(m, i);
  help_key_row_error(m, j);
  gfx_set_colours(m, 0xa7, 0);
  gfx_text(m, 0x57, 0x15a, m.literal(0xfd5b4));  // "ERROR: Duplicates not allowed."
  mark_dirty_rows(m, 0x55, 0x74, 0xff, 0x168);
  return true;
}

void help_switch(Mem& m, std::int32_t y0, std::int32_t y1, std::uint32_t on, std::uint32_t left, std::uint32_t right) {
  clear_rows(m, 0x117, y0 + 1, 0x173, y1 - 1, 0xa8);
  if (on != 0) {
    clear_rows(m, 0x145, y0 + 1, 0x173, y1 - 1, 0xa9);
    gfx_set_colours(m, 0xac, 0xa8);
    gfx_text(m, 0x11e, std::uint32_t(y0 + 3), left, 0x143);
    gfx_set_colours(m, 0xad, 0xa9);
    gfx_text(m, 0x14c, std::uint32_t(y0 + 3), right, 0x173);
  } else {
    clear_rows(m, 0x117, y0 + 1, 0x143, y1 - 1, 0xa9);
    gfx_set_colours(m, 0xac, 0xa8);
    gfx_text(m, 0x14c, std::uint32_t(y0 + 3), right, 0x173);
    gfx_set_colours(m, 0xad, 0xa9);
    gfx_text(m, 0x11e, std::uint32_t(y0 + 3), left, 0x143);
  }
  vline(m, 0x144, std::uint32_t(y0), std::uint32_t(y1), 0xaa);
  mark_dirty_rows(m, 0x116, y0, 0x174, y1);
}

void help_detail_lines(Mem& m) {
  gfx_set_colours(m, 0xac, 0);
  clear_rows(m, 0x193, 0x13c, 0x21d, 0x152, 0xa8);
  switch (m.r32(m.g(0x168388))) {
    case 0:
      gfx_text(m, 0x198, 0x13c, m.literal(0xfd5f7));  // Gouraud Shading On
      gfx_text(m, 0x198, 0x148, m.literal(0xfd60a));  // Texture Mapping On
      break;
    case 1:
      gfx_text(m, 0x198, 0x13c, m.literal(0xfd61d));  // Gouraud Shading On
      gfx_text(m, 0x198, 0x148, m.literal(0xfd630));  // Texture Mapping Off
      break;
    case 2:
      gfx_text(m, 0x198, 0x13c, m.literal(0xfd644));  // Gouraud Shading Off
      gfx_text(m, 0x198, 0x148, m.literal(0xfd658));  // Texture Mapping Off
      break;
    default: break;
  }
  mark_dirty_rows(m, 0x193, 0x13c, 0x21d, 0x153);
}

void help_sound(Mem& m, Fallback& fallback, std::uint32_t n) {
  const std::uint32_t at = m.g(0x2113e8) + 4 * n;
  if (std::int32_t(m.r32(at)) < clock_now(m)) {
    const std::uint32_t volume = game_clock(m);  // 0x13b74: the effects' volume
    play_sound(m, fallback, m.r32(m.g(0x211498) + 4 * n), 1, 8, 0, volume);  // 0x74bb4
    m.w32(at, std::uint32_t(clock_now(m) + 0x48));
  } else if (std::int32_t(m.r32(at)) - clock_now(m) > 0x48) {
    m.w32(at, 0);
  }
}

void help_switch_press(Mem& m, Fallback& fallback, std::uint32_t mouse) {
  const std::uint32_t timer = m.g(0x2113e4);
  std::int32_t gap = std::int32_t(m.r32(timer)) - clock_now(m);
  if (gap <= 0) gap = -gap;
  if (gap > 0x110d) m.w32(timer, std::uint32_t(clock_now(m)));
  std::uint32_t side = 0;
  const std::int32_t x = std::int32_t(m.r32(mouse + 0xc)), y = std::int32_t(m.r32(mouse + 0x10));
  if (x > 0x116 && x < 0x174) {
    if (x > 0x144) side = 1;
    if (y > 0x82 && y < 0x90) {
      m.w32(m.g(0x168384), side);
      help_sound(m, fallback, 1);
      help_switch(m, 0x82, 0x90, side, m.literal(0xfd5d6), m.literal(0xfd5d3));  // Off / On
      sound_by_id(m, fallback, m.r32(m.g(0x168384)) != 0 ? 0xc : 0xd, 0);  // 0x75090
    }
    if (y > 0xac && y < 0xba) {
      m.w32(m.g(0x211488), side);
      help_sound(m, fallback, 1);
      view_detail(m, m.r32(m.g(0x211488)));  // 0xb966c
      help_switch(m, 0xac, 0xba, side, m.literal(0xfd5dd), m.literal(0xfd5da));  // 1x / 2x
    }
    if (y > 0xd6 && y < 0xe4) {
      m.w32(m.g(0x211484), side);
      help_sound(m, fallback, 1);
      help_switch(m, 0xd6, 0xe4, side, m.literal(0xfd5e3), m.literal(0xfd5e0));  // Off / On
    }
    return;
  }
  if (!(x > 0x19a && x < 0x21a && y > 0x119 && y < 0x137)) return;
  if (std::int32_t(m.r32(timer)) > clock_now(m)) return;
  help_sound(m, fallback, 1);
  const std::uint32_t field = detail_field(m, m.r32(m.g(0x211494)));
  m.w32(timer, std::uint32_t(clock_now(m) + 0x48));
  const std::uint32_t level = m.g(0x168388);
  m.w32(level, m.r32(level) + 1);
  if (std::int32_t(m.r32(level)) > 2) m.w32(level, 0);
  clear_rows(m, 0x19b, 0x12a, 0x219, 0x136, 0xa9);
  gfx_set_colours(m, 0xad, 0xa9);
  auto choose = [&](std::uint32_t text, std::uint32_t value) {
    gfx_text(m, 0x1b6, 0x12c, m.literal(text));
    m.w32(m.g(0x21148c), value);
    m.w32(field, m.r32(m.g(0x21148c)));
  };
  switch (m.r32(level)) {
    case 0: choose(0xfd5e7, 0); break;       // High
    case 1: choose(0xfd5ec, 0x3000); break;  // Medium
    case 2: choose(0xfd5f3, 0x3800); break;  // Low
    default: break;
  }
  mark_dirty_rows(m, 0x19a, 0x119, 0x21a, 0x137);
  help_detail_lines(m);
}

bool help_button_press(Mem& m, Fallback& fallback, std::uint32_t mouse, std::uint32_t esp) {
  const std::int32_t x = std::int32_t(m.r32(mouse + 0xc)), y = std::int32_t(m.r32(mouse + 0x10));
  if (y < 0x166 || y > 0x18a) return false;
  const std::uint32_t save_esp = esp - 0x10 - 0xc - 4;  // 0x9a277 called from this frame
  if (x > 0x56 && x < 0xce) {  // DEFAULT
    every_detail(m, 0);
    for (std::uint32_t k = 0; k < 0x10; ++k) m.w32(m.g(0x211404) + 4 * k, m.r32(m.g(0x1680f4) + 4 * k));
    m.w32(m.g(0x210e08), 0);
    m.w32(m.g(0x210e48), 0);
    m.w32(m.g(0x211388), 0);
    m.w8(m.g(0x167f91), 1);
    help_sound(m, fallback, 2);
    help_save_options(m, fallback, save_esp);
    return true;
  }
  if (x > 0x103 && x < 0x17b) {  // CANCEL
    copy(m, m.g(0x211404), m.g(0x211444), 0x40);
    every_detail(m, m.r32(m.g(0x211490)));
    help_sound(m, fallback, 2);
    return true;
  }
  if (x > 0x1b3 && x < 0x22a) {  // USE
    if (help_duplicates(m, fallback)) return false;
    every_detail(m, m.r32(m.g(0x21148c)));
    m.w32(m.g(0x210e08), m.r32(m.g(0x211488)));
    m.w32(m.g(0x210e48), m.r32(m.g(0x168384)) == 0 ? 1 : 0);
    m.w32(m.g(0x211388), m.r32(m.g(0x21148c)));
    m.w8(m.g(0x167f91), m.r8(m.g(0x211484)));
    help_sound(m, fallback, 2);
    help_save_options(m, fallback, save_esp);
    return true;
  }
  return false;
}

void help_save_options(Mem& m, Fallback& fallback, std::uint32_t esp) {
  const std::uint32_t ebp = esp - 0x10, magic = ebp - 4, name = ebp - 0x108;
  m.w32(magic, 0x41322314);
  fallback.call(0xb0b03, {name, m.g(0xfd66c), m.g(0x189560)});  // "%ssavegame\options.dat"
  const std::uint32_t f = fallback.call(0xb0d1e, {name, m.g(0xfd683)});  // "wb"
  if (f == 0) {
    fallback.call(0x27eac, {m.literal(0xfd686), name});  // "Could not save to %s"
    return;
  }
  fallback.call(0xb1123, {magic, 4, 1, f});
  fallback.call(0xb1123, {m.g(0x211488), 4, 1, f});
  fallback.call(0xb1123, {m.g(0x168384), 4, 1, f});
  fallback.call(0xb1123, {m.g(0x21148c), 4, 1, f});
  fallback.call(0xb1123, {m.g(0x211484), 4, 1, f});
  fallback.call(0xb1123, {m.g(0x211404), 4, 0x10, f});
  fallback.call(0xb1123, {magic, 4, 1, f});
  fallback.call(0xb0f7e, {f});
}

void help_open(Mem& m, Fallback& fallback) {
  const std::uint32_t record = fallback.call(0x279a8, {0xb8, m.g(0xfd4a1), 0x214});  // new, ..\space\help.cpp
  const std::uint32_t sprite = record != 0 ? fallback.call(0x23ce6, {record, m.g(0xfd4b3), 0}) : 0;  // final.spr
  fallback.call(0x2421e, {sprite, 0x140, 0x1a2, 0x29a});
  fallback.call(0x20d30, {sprite});
  fallback.call(0x1be4d, {m.g(0x18aa44), 0});
  mark_dirty_rows(m, 0, 0, 0x27f, 0x1df);
  if (sprite != 0) fallback.call(0x279d0, {fallback.call(0x240f2, {sprite, 0})});
  clear_rows(m, 0x55, 0x74, 0x77, 0x154, 0xa8);
  for (std::uint32_t k = 0; k < 0x11; ++k) hline(m, k * 0xe + 0x74, 0x55, 0xff, 0xaa);
  hline(m, 0x74, 0x55, 0xff, 0xaa);
  hline(m, 0x154, 0x55, 0xff, 0xaa);
  clear_rows(m, 0x18f, 0x80, 0x222, 0x10d, 0);
  help_key_rows(m);
  three_lines(m);
  m.w32(m.g(0x16838c), 0x18f);
  m.w32(m.g(0x168390), 0x80);
  m.w32(m.g(0x168394), 0x223);
  m.w32(m.g(0x168398), 0x10d);
  m.w32(m.g(0x16839c), 0x94);
  m.w32(m.g(0x1683a0), 0x8d);
  m.w32(m.g(0x1683a4), m.r32(m.g(0x168390)) * 0x280 + m.r32(m.g(0x16838c)));
  screen_view(m, fallback);                // 0x9a6cf
  view_detail(m, m.r32(m.g(0x210e08)));   // 0xb966c
  view_rectangle(m, 0.0f, 0.0f, 1.0f, 1.0f, 0.5f, 0.5f, 0xaab);  // 0xb9744
}

void help_close(Mem& m, Fallback& fallback) {
  auto set = [&](std::uint32_t x0, std::uint32_t y0, std::uint32_t x1, std::uint32_t y1, std::uint32_t w, std::uint32_t h,
                 std::uint32_t start) {
    m.w32(m.g(0x16838c), x0);
    m.w32(m.g(0x168390), y0);
    m.w32(m.g(0x168394), x1);
    m.w32(m.g(0x168398), y1);
    m.w32(m.g(0x16839c), w);
    m.w32(m.g(0x1683a0), h);
    m.w32(m.g(0x1683a4), start);
  };
  if (m.r8(m.r32(m.g(0x1896a4)) + 0x74) != 0) set(0x13f, 0x17, 0x27f, 0xf3, 0x140, 0xdc, 0x3abf);  // the panelled view
  else set(0, 0x13, 0x280, 0x128, 0x281, 0x116, 0x2f80);                                           // the full view
  screen_view(m, fallback);
  view_detail(m, m.r32(m.g(0x210e08)));
  view_rectangle(m, 0.0f, 0.0f, 1.0f, 1.0f, 0.5f, 0.5f, 0xaab);
  redraw_space_screen(m, fallback);  // 0x77265
}

void help_loop(Mem& m, Fallback& fallback, std::uint32_t esp) {
  const std::uint32_t ebp = esp - 0x10;
  const std::uint32_t mouse = ebp - 0xbc, vec = ebp - 0x8c, egg_at = ebp - 0x258;
  bool done = false;                                   // -4
  std::int32_t last_x = 0, last_y = 0, settle = 0;     // -0x64, -0x80, -0x7c
  std::int32_t row = 0, blink = 0, editing = 0;        // -0x78, -0x24, -0x68
  const std::int32_t double_view_flag = 0;             // -0x60: never set
  std::int32_t key_wait = 0;                           // -0x5c
  std::uint32_t a = 0, b = 0, c = 0;                   // -0x58, -0x54, -0x50
  std::int32_t blip1_at = 0, blip2_at = 0;             // -0x4c, -0x48
  std::int32_t blip1_x = 0x1b7, blip2_y = 0xa8;        // -0x44, -0x40
  std::int32_t blip1_dx = 1, blip2_dy = -1;            // -0x3c, -0x38
  std::int32_t dx_at = 0, dy_at = 0;                   // -0x34, -0x10
  std::int32_t last_clock = 0;                         // -0xc
  float step = 0.0f;                                   // -8
  m.w32(m.g(0x211494), 0);
  std::uint32_t current = ship(m, 0);                  // -0x74
  std::uint32_t object = m.r32(current + 0xc4);        // -0x20
  m.w32(m.g(0x211490), m.r32(detail_field(m, 0)));
  copy(m, m.g(0x211444), m.g(0x211404), 0x40);         // the keys as they were (CANCEL, Esc)
  aim_camera(m, object, vec, a, b, c);
  std::uint32_t stars[0x50];
  for (std::uint32_t k = 0; k < 0x50; ++k) {
    std::uint32_t v = (random_below(m, m.r32(m.g(0x16839c))) + 0x18f) << 16;
    v |= random_below(m, m.r32(m.g(0x1683a0))) + 0x80;
    stars[k] = v;
  }
  m.w32(m.g(0x211488), m.r32(m.g(0x210e08)));
  m.w32(m.g(0x168384), m.r32(m.g(0x210e48)) == 0 ? 1 : 0);
  m.w32(m.g(0x21148c), m.r32(m.g(0x211388)));
  m.w32(m.g(0x211484), m.r8(m.g(0x167f91)));
  const std::uint32_t detail = m.r32(m.g(0x211490));
  std::uint32_t level = 0, text = 0xfd4d5;  // High
  if (detail == 0) text = 0xfd4c5;
  else if (detail == 0x3000) level = 1, text = 0xfd4ca;  // Medium
  else if (detail == 0x3800) level = 2, text = 0xfd4d1;  // Low
  m.w32(m.g(0x168388), level);
  gfx_text(m, 0x1b6, 0x12c, m.literal(text));
  help_detail_lines(m);
  mark_dirty_rows(m, 0x19a, 0x119, 0x21a, 0x137);
  help_switch(m, 0x82, 0x90, m.r32(m.g(0x168384)), m.literal(0xfd4dd), m.literal(0xfd4da));  // Stars Off / On
  help_switch(m, 0xac, 0xba, m.r32(m.g(0x211488)), m.literal(0xfd4e4), m.literal(0xfd4e1));  // Resolution 1x / 2x
  help_switch(m, 0xd6, 0xe4, m.r32(m.g(0x211484)), m.literal(0xfd4ea), m.literal(0xfd4e7));  // Radar Off / On
  last_clock = clock_now(m);
  const std::uint32_t esp_below = ebp - 0x258;  // the frame's bottom
  do {
    // The time since the last pass (always 1 as written: the last clock minus the new one), as a
    // fraction of 0x123 units.
    std::int32_t elapsed = last_clock - clock_now(m);
    if (elapsed <= 1) elapsed = 1;
    if (elapsed >= 0x123) elapsed = 0x123;
    step = float(double(elapsed) / double(m.rf(m.g(0xfd4ee))));
    last_clock = clock_now(m);
    clear_rows(m, 0x18f, 0x80, 0x223, 0x10d, 0);
    mark_dirty_rows(m, 0x18f, 0x80, 0x223, 0x10d);
    if (m.r32(m.g(0x168384)) != 0)
      for (std::uint32_t k = 0; k < 0x50; ++k)
        put_pixel(m, std::int32_t(stars[k]) >> 16, std::int32_t(stars[k] & 0xffff), 0x87);  // 0x3508c
    if (m.r32(m.g(0x211484)) != 0) {  // the radar's two blips wander along the view's edges
      const std::uint32_t pictures = m.r32(m.r32(m.g(0x1896a4)) + 0xc);
      draw_sprite(m, std::uint32_t(blip1_x), 0x105, m.r32(pictures + 0x21c));
      if (blip1_at < clock_now(m)) {
        const std::uint32_t r = random_below(m, 0x48);
        blip1_at = clock_now(m) + std::int32_t(r);
        blip1_x += blip1_dx;
        if (blip1_x <= 0x197) blip1_x = 0x197;
        if (blip1_x >= 0x21b) blip1_x = 0x21b;
      }
      draw_sprite(m, 0x21e, std::uint32_t(blip2_y), m.r32(pictures + 0x214));
      if (blip2_at < clock_now(m)) {
        const std::uint32_t r = random_below(m, 0x48);
        blip2_at = clock_now(m) + std::int32_t(r);
        blip2_y += blip2_dy;
        if (blip2_y <= 0x88) blip2_y = 0x88;
        if (blip2_y >= 0x105) blip2_y = 0x105;
      }
      if (dx_at < clock_now(m)) {
        blip1_dx = std::int32_t(random_below(m, 100)) > 0x32 ? -2 : 2;
        const std::uint32_t r = random_below(m, 0x48c);
        dx_at = clock_now(m) + std::int32_t(r);
      }
      if (dy_at < clock_now(m)) {
        blip2_dy = std::int32_t(random_below(m, 100)) > 0x32 ? -2 : 2;
        const std::uint32_t r = random_below(m, 0x48c);
        dy_at = clock_now(m) + std::int32_t(r);
      }
    }
    begin_frame(m);                           // 0xbcd34
    object_effects_on(m, fallback, current);  // 0x7adc9
    {
      NativePipeline pipeline(m, fallback);
      render_object(m, pipeline, object);     // 0xbb504
    }
    object_effects_off(m, current);           // 0x7acea
    double_view(m);                           // 0xbcd68 → 0xbdc60
    fallback.call(0x27bff, {mouse});
    const std::int32_t mx = std::int32_t(m.r32(mouse + 0xc)), my = std::int32_t(m.r32(mouse + 0x10));
    auto distance = [](std::int32_t d) { return d > 0 ? d : -d; };
    if (distance(last_x - mx) < 10 && distance(last_y - my) < 10) {  // a press where the last one was
      if (settle > clock_now(m)) {
        m.w8(mouse + 1, 0);
        last_x = mx;
        last_y = my;
      } else if (distance(settle - clock_now(m)) > 0x110d) {
        settle = clock_now(m);
      }
    }
    if (editing != 0 && editing < clock_now(m)) {  // the row waiting for a key blinks
      blink = blink == 1 ? 0 : 1;
      const std::int32_t x = 0x78, y = row * 0xe + 0x74;
      if (blink != 0) {
        gfx_set_colours(m, 0xa9, 0xac);
        clear_rows(m, 0x56, y + 1, x - 1, y + 0xd, 0xac);
        gfx_text(m, 0x5a, std::uint32_t(y + 3), m.g(0xfd4f2));  // "????"
        gfx_set_colours(m, 0xa8, 0xae);
        gfx_text(m, std::uint32_t(x + 5), std::uint32_t(y + 3), action_name(m, row));
      } else {
        clear_rows(m, 0x56, y + 1, x - 1, y + 0xd, 0xac);
        clear_rows(m, x + 1, y + 1, x + 0x87, y + 0xd, 0xae);
      }
      mark_dirty_rows(m, 0x55, y, 0xff, y + 0xe);
      editing = clock_now(m) + 0x48;
    }
    if (m.r8(mouse + 1) != 0) {
      if (mx > 0x55 && mx < 0xff && my > 0x74 && my < 0x154) {  // a row of the key table
        row = (my - 0x74) / 0xe;
        help_sound(m, fallback, 1);
        help_key_rows(m);
        if (row < 0 || row > 0x10) editing = 0;
        else lit_row(m, row);
        three_lines(m);
        editing = clock_now(m);
      } else {
        editing = 0;
        if (blink != 0) help_key_rows(m);
      }
      help_switch_press(m, fallback, mouse);
      done = help_button_press(m, fallback, mouse, esp_below - 8);  // one argument and the return address
    }
    const std::uint32_t event = read_key_event(m, fallback);  // 0x28429
    const std::uint32_t key = next_key(m, event);             // 0x285a7
    if (key != 0 && editing != 0) {  // the key for the row
      for (std::uint32_t k = 0; k < 0x4a; ++k) {
        if (key == 0x3b00 || key == 0x100) {
          help_sound(m, fallback, 0);
          gfx_set_colours(m, 0xa7, 0);
          clear_rows(m, 0x57, 0x15a, 0xff, 0x163, 0);
          gfx_text(m, 0x57, 0x15a, m.literal(key == 0x3b00 ? 0xfd4f7 : 0xfd517));  // F1 / ESC cannot be reassigned.
          mark_dirty_rows(m, 0x55, 0x74, 0xff, 0x168);
          break;
        }
        if (key == m.r32(m.g(0x1680f4) + 4 * k)) {
          m.w32(m.g(0x211404) + 4 * std::uint32_t(row), key);
          help_key_rows(m);
          three_lines(m);
          editing = 0;
          break;
        }
      }
    } else if (key_wait < clock_now(m)) {
      bool moved = false;
      auto down = [&] {
        key_wait = clock_now(m) + 0x14;
        if (++row >= 0x10) row = 0;
        moved = true;
      };
      switch (key) {
        case 0x1c00:  // Enter: the row waits for a key
          key_wait = clock_now(m) + 0x14;
          editing = clock_now(m);
          break;
        case 0x4800:  // Up
          --row;
          key_wait = clock_now(m) + 0x14;
          if (row < 0) row = 0xf;
          moved = true;
          break;
        case 0x5000: down(); break;  // Down
        case 0x100:  // Esc: as CANCEL
          done = true;
          copy(m, m.g(0x211404), m.g(0x211444), 0x40);
          every_detail(m, m.r32(m.g(0x211490)));
          break;
        case 0xf00: {  // Tab: the next ship in the view (and the next row)
          c = b = a = 0;
          const std::uint32_t at = m.g(0x211494);
          m.w32(at, m.r32(at) + 1);
          if (m.r32(at) >= m.r32(ships(m))) m.w32(at, 0);
          current = ship(m, m.r32(at));
          object = m.r32(current + 0xc4);
          m.w32(m.r32(object + 0x18) + 4, m.r32(m.g(0x21148c)));
          if (std::int32_t(m.r32(ship(m, m.r32(at)) + 0x110)) >= 0x2000) {
            std::uint32_t material = m.r32(m.r32(m.r32(object + 0x18) + 8) + 0xc);
            for (std::int32_t k = 0; k < std::int32_t(m.r32(ship(m, m.r32(at)) + 0x118)); ++k) {
              if (material != 0) m.w32(material + 4, 0x2000);
              material += 0x24;
            }
          }
          aim_camera(m, object, vec, a, b, c);
          down();
          break;
        }
        default: break;
      }
      if (moved) {
        help_sound(m, fallback, 1);
        help_key_rows(m);
        lit_row(m, row);
        three_lines(m);
      }
    }
    // the ship turns by 0x3000 × step on each axis
    const std::int32_t turn = truncate_to_int(double(step) * double(m.rf(m.g(0xfd540))));  // 0xb6dca: chopped
    a = (a + std::uint32_t(turn)) & 0x3fff;
    b = (b + std::uint32_t(turn)) & 0x3fff;
    c = (c + std::uint32_t(turn)) & 0x3fff;
    turn_object(m, object, a, b, c);
    if (double_view_flag >= 2) double_view(m);
    fallback.call(0x2769f, {});
    sound_service(m, fallback);  // 0x756a4
    // A test ship (BX.BIN) added with the cheat flag 0x20fb70, which this screen clears on entry.
    if (m.r32(m.g(0x20fb70)) != 0 && gi(m, 0x10332c) != -1 && std::int8_t(m.r8(m.g(0x211400))) == 0 &&
        m.r32(m.g(0x18955c)) == 1) {
      m.wf(egg_at, float(std::int32_t(random_below(m, 5000))));
      m.wf(egg_at + 4, float(std::int32_t(random_below(m, 5000))));
      m.wf(egg_at + 8, float(std::int32_t(random_below(m, 5000))));
      const std::int32_t which = gi(m, 0x10332c);
      m.w8(m.g(0x211400), which >= 0 && which <= 7 ? std::uint8_t(which + 0x42) : 0);
      const std::uint32_t n = m.r32(ships(m));
      m.w32(ships(m), n + 1);
      const std::uint32_t s = create_ship(m, fallback, 10, 0x5000, m.g(0xfd544), n, esp_below - 0x10 - 4);  // 0x93ac8
      m.w32(ships(m) + 0x10 + 4 * n, s);
      if (n == 0) log_message(m, fallback, 0, m.literal(0xfd54b));
      if (n == 6) {
        log_message(m, fallback, 6, m.literal(0xfd56b));
        log_message(m, fallback, n, m.literal(0xfd586));
      }
      place_ship(m, ship(m, n), egg_at);  // 0x94bc4
    }
  } while (!done);
}

void help_screen(Mem& m, Fallback& fallback, std::uint32_t esp) {
  if (m.r8(m.g(0x210d95)) == 0) return;
  const std::uint32_t ebp = esp - 0x10;
  const std::uint32_t clock = m.r32(m.g(0x159554));
  gfx_save_state(m);
  gfx_set_target(m, 0);
  m.w32(m.g(0x20fb70), 0);
  const std::uint32_t palette = ebp - 0x304;
  copy(m, palette, m.g(0x20f6e8), 0x300);
  m.w32(m.g(0x211498), fallback.call(0x21f54, {m.g(0xfd494), 0, 0}));  // WARNINGC.MAC
  m.w32(m.g(0x21149c), m.r32(m.g(0x21092c)));
  m.w32(m.g(0x2114a0), m.r32(m.g(0x210924)));
  gfx_set_colours(m, 0xad, 0xa9);
  help_open(m, fallback);
  for (std::uint32_t k = 0; k < 0x21; ++k) m.w8(m.g(0x20f9c7) + k, 0);  // memset: the sensor display's colours
  fallback.call(0x148f8, {});
  play_sound(m, fallback, 0, 3, 8, 0, game_clock(m));  // every sound stopped
  help_loop(m, fallback, ebp - 0x304 - 4);
  play_sound(m, fallback, 0, 3, 8, 0, game_clock(m));
  help_close(m, fallback);
  gfx_restore_state(m);
  fallback.call(0x221b8, {m.r32(m.g(0x211498))});
  copy(m, m.g(0x20f6e8), palette, 0x300);
  m.w32(m.g(0x159554), clock);
}

// ---- enhanced drawing's menu (OpenAFU's own; not in the original)

namespace {
std::string c_string(Mem& m, std::uint32_t at) {
  std::string out;
  for (std::uint32_t k = 0; k < 64 && at; ++k) {
    const char c = char(m.r8(at + k));
    if (!c) break;
    out += c;
  }
  return out;
}
const std::uint32_t kDetail[3] = {0, 0x3000, 0x3800};
}  // namespace

CombatSettings read_combat_settings(Mem& m) {
  CombatSettings s;
  const std::uint32_t d = m.r32(m.g(0x211388));
  s.detail = d == 0x3000 ? 1 : d == 0x3800 ? 2 : 0;
  s.stars = m.r32(m.g(0x210e48)) == 0;
  s.radar = m.r8(m.g(0x167f91)) != 0;
  s.half_size = m.r32(m.g(0x210e08)) != 0;
  for (std::uint32_t k = 0; k < 16; ++k) s.keys[k] = key_at(m, std::int32_t(k));
  return s;
}

CombatOptionsInfo read_combat_options_info(Mem& m) {
  CombatOptionsInfo info;
  for (std::uint32_t k = 0; k < 16; ++k) {
    info.actions[k] = c_string(m, action_name(m, std::int32_t(k)));
    info.default_keys[k] = m.r32(m.g(0x1680f4) + 4 * k);
  }
  for (std::uint32_t k = 0; k < 0x4a; ++k)
    info.keys.emplace_back(m.r32(m.g(0x1680f4) + 4 * k), c_string(m, m.r32(m.g(0x16821c) + 4 * k)));
  return info;
}

void apply_combat_settings(Mem& m, Fallback& fallback, const CombatSettings& s, std::uint32_t esp) {
  const std::uint32_t detail = kDetail[s.detail >= 0 && s.detail <= 2 ? s.detail : 0];
  // the screen's own copies, which options.dat is written from (0x9a277)
  m.w32(m.g(0x168388), std::uint32_t(s.detail));
  m.w32(m.g(0x21148c), detail);
  m.w32(m.g(0x168384), s.stars ? 1 : 0);
  m.w32(m.g(0x211484), s.radar ? 1 : 0);
  const bool resized = (m.r32(m.g(0x210e08)) != 0) != s.half_size;
  m.w32(m.g(0x211488), s.half_size ? 1 : 0);
  for (std::uint32_t k = 0; k < 16; ++k) m.w32(m.g(0x211404) + 4 * k, s.keys[k]);
  // as USE (0x9980f)
  every_detail(m, detail);
  m.w32(m.g(0x210e08), m.r32(m.g(0x211488)));
  m.w32(m.g(0x210e48), s.stars ? 0 : 1);
  m.w32(m.g(0x211388), detail);
  m.w8(m.g(0x167f91), s.radar ? 1 : 0);
  if (resized) view_detail(m, m.r32(m.g(0x210e08)));  // (the original's screen does it on closing, 0x996e9)
  help_save_options(m, fallback, esp);
}

void options_menu(Mem& m, Fallback& fallback, std::uint32_t esp, const OptionsFrame& frame) {
  if (m.r8(m.g(0x210d95)) == 0) return;
  const std::uint32_t clock = m.r32(m.g(0x159554));
  play_sound(m, fallback, 0, 3, 8, 0, game_clock(m));  // every sound stopped, as 0x97e30
  const CombatOptionsInfo info = read_combat_options_info(m);
  CombatSettings now = read_combat_settings(m);
  for (;;) {
    CombatSettings want = now;
    const bool open = frame(info, want);
    if (!(want == now)) {
      apply_combat_settings(m, fallback, want, esp - 0x20);
      now = read_combat_settings(m);
    }
    if (!open) break;
  }
  play_sound(m, fallback, 0, 3, 8, 0, game_clock(m));
  m.w32(m.g(0x159554), clock);
}

}  // namespace afu::space
