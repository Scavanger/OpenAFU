// SPDX-License-Identifier: GPL-3.0-or-later
// Astrogation (astro/astro.cpp 0x4828f): the star charts on astropnl.ast. Three views: the galaxy
// (all 512 sectors, 0x4d05f), a sector (its systems, 0x4b746) and a star system (its planets,
// fractal pictures, 0x4c29a); the info panel (SEE INFO / COURSE / DISPLAY), the selection's
// coordinates, the ship's, and the course to set before the ship goes to warp.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "afu/astro/planets.h"
#include "afu/astro/universe.h"
#include "afu/bitmaps.h"
#include "afu/sprite/render.h"

namespace afu::astro {

// What is picked (0x2102f0, the view list's entries the same): sector, system, planet, moon,
// special place (list A), thing (0x28-byte), and a game object (+0xc, e.g. a ship).
struct Selection {
  std::int16_t sector = -1, system = -1, planet = -1, moon = -1, special = -1, thing = -1;
  std::int32_t object = -1;
  bool operator==(const Selection&) const = default;
};

// An entry of the view's list (0x2102ec, 0x20 bytes)
struct ViewEntry {
  Selection s;
  std::int16_t x = 0, y = 0;    // +0x10: on the screen
  std::int16_t bx = 0, by = 0;  // +0x14: its foot on the sector's floor (grid on)
  std::int16_t w = 0, h = 0;    // +0x18: its box for clicks
  std::int16_t colour = 0;      // +0x1c
  std::int16_t flags = 0;       // +0x1e: 1 ..., 2 known, 4 a special place
};

// The projection (astro/astgrid.cpp 0x53df1 / 0x5b20c / 0x540be): angles in degrees, the centre
// in light years, the screen point it lands on and the viewing distance.
struct Projection {
  std::array<float, 9> m{};
  std::int32_t cx = 0, cy = 0, cz = 0;
  int sx = 0, sy = 0;
  std::int32_t distance = 0;
  void set(int a, int b, std::int32_t x, std::int32_t y, std::int32_t z, int screen_x, int screen_y, std::int32_t dist);
  // 0x53f9c (the point's parts are taken as shorts, as the original passes them)
  std::array<int, 2> point(std::int32_t x, std::int32_t y, std::int32_t z) const;
  // 0x5402d: also the depth after turning
  std::array<int, 2> point(std::int32_t x, std::int32_t y, std::int32_t z, float& depth) const;
};

// 0x34e62: a line, drawn only when both ends are inside the clip rectangle (the whole screen here)
void draw_line(sprite::Canvas& c, int x0, int y0, int x1, int y1, std::uint8_t colour);

struct AstroFonts {
  const Font* f0 = nullptr;  // font0.fon (labels, coloured)
  const Font* f2 = nullptr;  // font2.fon (the panel's blue)
  const Font* f4 = nullptr;  // font4.fon (titles)
};

struct Astro {
  bool open = false;
  const Universe* u = nullptr;
  std::vector<std::uint8_t>* state = nullptr;  // save block 1 (ast_stat.dat layout)
  std::vector<IndexedBitmap> pics;             // astro.mrg
  int view = 0;                 // 0x210258+3: 0 galaxy, 1 sector, 2 system
  int info_tab = 0;             // 0x210259: 0 SEE INFO, 1 COURSE, 2 DISPLAY
  Selection sel;                // 0x2102f0
  int angle_a = 6, angle_b = 3; // 0x2102bc (turning, "A"), 0x2102be (elevation, "E")
  bool turning = true;          // 0x2102d2
  int turn_dir_a = -3, turn_dir_b = 0;  // 0x2102e6, 0x2102ea
  int turn_start_a = 6, turn_start_b = 3, turn_clock = 0;  // 0x2102e4, 0x2102e8, 0x2102e0
  std::int32_t speed = 500, speed_alt = 10;  // 0x21025c, 0x210260
  std::uint16_t known_filter = 0;  // 0x2102cc
  std::uint16_t kinds = 0x1f;      // 0x2102ce: the sector alignments shown (STARS, FEDERATION, ...)
  std::uint16_t display = 3;       // 0x2102d0: 1 grid, 2 stars, 4, 8
  std::int32_t sx = 0, sy = 0, sz = 0;   // 0x210298: the selected sector
  std::int32_t lx = 0, ly = 0, lz = 0;   // 0x2102a4: the selection's place inside its sector
  std::int32_t tx = 0, ty = 0, tz = 0;   // 0x2102b0
  double travel = 0, distance = 0;       // 0x210280, 0x210288 (light years)
  std::vector<ViewEntry> list;           // 0x2102ec
  int sector_now = 0;                    // 0x2102d8: the sector the views are about
  int last_arrow = -100000;              // 0x210234: when an arrow was last pressed
  std::vector<std::string> sounds;       // sounds and voices to play (the caller empties it)
  sprite::Canvas screen;                 // what the original leaves on the screen between redraws
};

// 0x4828f up to the window loop, from the ship's state and an optional target.
bool open_astro(Astro& a, const Universe& u, std::vector<std::uint8_t>& state, const std::vector<std::uint8_t>& background,
                const std::vector<IndexedBitmap>& pics, int clock);
// The turning (0x437d3) and redraws.
void astro_tick(Astro& a, int clock);
void draw_astro(sprite::Canvas& out, Astro& a, const AstroFonts& fonts);
// A press. Returns 0 nothing, 1 BRIDGE, 2 COMPUTER, 3 ENGINEERING.
int astro_press(Astro& a, int x, int y, int clock);
// 0x4828f after the loop: the view's state back into the ship's state.
void close_astro(Astro& a);

}  // namespace afu::astro
