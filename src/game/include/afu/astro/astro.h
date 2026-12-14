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

#include "afu/astro/fractal.h"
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
  // (a, b may have parts of a degree, from dragging; whole degrees give the original's numbers)
  void set(double a, double b, std::int32_t x, std::int32_t y, std::int32_t z, int screen_x, int screen_y, std::int32_t dist);
  // 0x53f9c (the point's parts are taken as shorts, as the original passes them)
  std::array<int, 2> point(std::int32_t x, std::int32_t y, std::int32_t z) const;
  // 0x5402d: also the depth after turning
  std::array<int, 2> point(std::int32_t x, std::int32_t y, std::int32_t z, float& depth) const;
  // (for drawing by the graphics card) where the point lands exactly, before the original chops it,
  // in pixel-centre terms: the pixel (x, y) spans x..x + 1, so the original's pixel is within a pixel
  std::array<float, 2> exact(std::int32_t x, std::int32_t y, std::int32_t z, float& depth) const;
};

// What the galaxy and sector charts drew (for drawing them again by the graphics card), in the order
// drawn: positions both as the original drew them (whole pixels) and exactly, with the depth after
// turning (greater is further) for the depth fade.
struct ChartItem {
  enum Kind : std::uint8_t { Line, Dot, Picture, Pixels } kind = Line;
  std::uint8_t colour = 0;   // Line, Dot
  std::uint8_t shape = 0;    // Dot: 0 one pixel, 1 a plus of five, 2 a ring of eight round it;
                             // Line: 1 drawn as hline / vline (ends included, no clip test)
  int pic = -1;              // Picture: index into the charts' pictures
  int scale = 0x100;         // Picture: 0x100 drawn whole (0x32b99); else scaled (0x32c44)
  // Line: its ends; Dot: its place; Picture: top left, width and height as drawn;
  // Pixels: the first of ChartScene::pixels and how many
  int ix0 = 0, iy0 = 0, ix1 = 0, iy1 = 0;
  // the same exactly (Picture: top left, width and height)
  float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  float d0 = 0, d1 = 0;      // depths at the ends (Dot, Picture: d0)
};
struct ChartScene {
  bool valid = false;
  int x0 = 10, y0 = 0x13, x1 = 0x183, y1 = 0x155;  // the chart's window (cleared to colour 0x80)
  float depth_range = 1;     // depths run from -depth_range (nearest) to +depth_range (furthest)
  std::vector<ChartItem> items;
  std::vector<std::pair<std::uint32_t, std::uint8_t>> pixels;  // texts' pixels (place y * 640 + x, colour)
  const std::vector<IndexedBitmap>* pics = nullptr;
  // the screen as the chart left it, and the pixels of the chart's window that drawing the kept items
  // again does not give (none when everything the chart drew was kept; shown as they are)
  std::vector<std::uint8_t> drawn;
  std::vector<std::uint32_t> leftover;
};

// The system view's turning planet as last drawn (for drawing it by the graphics card as a sphere).
struct PlanetScene {
  bool valid = false;
  int x0 = 0x8c, y0 = 0xb0;   // the 120 x 120 picture's top left
  const PlanetPicture* picture = nullptr;  // its surface map (256 x 168, palette indices) and image
  int turn = 0;               // the map columns turned, as the original draws it
  double turn_exact = 0;      // the same between whole columns (smooth spin)
  bool air = false;           // a planet class with air (for the optional glowing rim): H, J, K, L, M, N, S, T
  std::vector<std::uint8_t> drawn;  // the screen as the planet left it
};

// 0x34e62: a line, drawn only when both ends are inside the clip rectangle (the whole screen here)
void draw_line(sprite::Canvas& c, int x0, int y0, int x1, int y1, std::uint8_t colour);

struct AstroFonts {
  const Font* f0 = nullptr;  // font0.fon (labels, coloured)
  const Font* f2 = nullptr;  // font2.fon (the panel's blue)
  const Font* f4 = nullptr;  // font4.fon (titles)
};

// A ship travelling through the galaxy (the scripts' travel list 0x2115cc, newest first): its object,
// where it is now (+0x1c..+0x24), where it is going and its short name (+0x48)
struct Traveller {
  std::int32_t id = -1;
  std::int32_t x = 0, y = 0, z = 0;
  std::int32_t tx = 0, ty = 0, tz = 0;
  std::string name;
  bool moving = true;  // false: arrived, kept only while the chart's list still holds it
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
  // dragging the chart (not in the original): the angles' parts of a degree (shown and kept as whole
  // degrees; the arrows and the turning start from the whole ones), and the drag under way
  double frac_a = 0, frac_b = 0;
  struct ChartDrag {
    bool down = false;     // pressed on the chart, not released yet
    bool turning = false;  // moved more than 4 pixels: the view turns with the pointer (no click)
    int x0 = 0, y0 = 0;    // where it was pressed
    double a0 = 0, b0 = 0; // the angles then
  } drag;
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
  double travel = 0, distance = 0;       // 0x210280 (units: light years x 87600000 + time in systems), 0x210288 (light years)
  std::array<int, 6> times{};            // 0x210268: how long the journey takes (years .. seconds)
  std::vector<ViewEntry> list;           // 0x2102ec
  std::vector<Traveller> travellers;     // kept up to date by the caller
  bool autowarp = false;                 // 0x210358: an autowarp waits to engage (the room buttons are off)
  std::int16_t autowarp_kind = -1;       // 0x21034a: the kind of the last script autowarp's place (kept after it)
  int mode = 0;                          // 0x21025a: 0 warp, 1 impulse (the COURSE tab)
  int speed_clock = -100000;             // 0x210768: when the speed last changed
  int speed_interval = 100;              // 0x15a0f8: ticks between steps while a speed button is held
  std::string film;                      // a film to play now (the warp-out after ENGAGE)
  std::function<void(sprite::Canvas&)> draw_engine;  // engine.spr, drawn under the COURSE tab's buttons
  PlanetPicture planet;                  // 0x21035c: the selected planet's or moon's picture
  std::vector<std::uint8_t> planet_screen;  // what the screen holds under it (transparent pixels keep it)
  bool chart_redrawn = true;             // 0x4d80b ran since: the chart is cleared to 0x80
  bool planet_palette = false;           // its colours are new: they go to palette entries 1..0x7f
  int clock = 0;                         // the last tick's clock
  int turn_override = -1;                // tests: the planet picture's turn
  int engine_start = 0;                  // counts restarts of engine.spr's pictures (set 0 warp, 2 impulse; 0x45952)
  struct Record { std::string title, text; std::array<std::int16_t, 5> place{}; int kind = 0; };
  std::vector<Record> records;           // new sensor records (0x652ec) for the bridge's list
  Selection record_skip;                 // 0x210310: the autowarp's destination, already recorded (engaging
                                         // the same place then adds no second record)
  int sector_now = 0;                    // 0x2102d8: the sector the views are about
  bool engage_lit = false;               // 0x46566 drew the lit ENGAGE (picture 70) on the COURSE tab: it stays
                                         // until the next press redraws the tab
  int last_arrow = -100000;              // 0x210234: when an arrow was last pressed
  std::vector<std::string> sounds;       // sounds and voices to play (the caller empties it)
  sprite::Canvas screen;                 // what the original leaves on the screen between redraws
  // Enhanced drawing (not in the original; the game itself is the same with or without them):
  struct Enhance {
    bool record = false;        // keep `chart` for the graphics card
    bool smooth_turning = false;  // the turning and the arrows' steps shown in parts of a degree
    bool planet = false;        // keep `planet_scene` for the graphics card
    bool smooth_spin = false;   // the planet turned between whole map columns
    double zoom[2] = {1.0, 1.0};  // the mouse wheel: the galaxy's and the sector's viewing distance times this
  } enhance;
  ChartScene chart;             // the galaxy or sector chart as last drawn (when enhance.record)
  PlanetScene planet_scene;     // the system view's planet as last drawn (when enhance.planet)
  int step_da = 0, step_db = 0;      // smooth turning: the arrows' last step (degrees), shown gliding
  int step_clock = -100000;          // smooth turning: when that step began
};

// 0x4828f up to the window loop, from the ship's state and an optional target.
// `a` keeps its selection from the last time (the original keeps it while the game runs).
bool open_astro(Astro& a, const Universe& u, std::vector<std::uint8_t>& state, const std::vector<std::uint8_t>& background,
                const std::vector<IndexedBitmap>& pics, int clock, const Selection* target = nullptr);
// 0x4828f with 0x210350 set (a script's autowarp, 0x4f7ec): warp mode at the speed given (0x3de: as
// fast as the engines allow; 0: as it was), the COURSE tab, the destination into the sensor records;
// the next poll engages (0x437d3)
void start_autowarp(Astro& a, int speed);
// 0x43295: an autowarp asked for while astrogation is open: the selection becomes the place (a sector
// of -1 keeps the selection), the sector or system view, then as start_autowarp
void aim_astro(Astro& a, const Selection& place, int speed);
// 0x46566 pressed by the program (an autowarp's poll): true when the ship set off
bool astro_engage(Astro& a, int clock);
// The turning (0x437d3) and redraws.
void astro_tick(Astro& a, int clock);
void draw_astro(sprite::Canvas& out, Astro& a, const AstroFonts& fonts);
// A press. Returns 0 nothing, 1 BRIDGE, 2 COMPUTER, 3 ENGINEERING, 4 ENGAGE done (back to the bridge).
int astro_press(Astro& a, int x, int y, int clock);
// The button still held at (x, y): the speed buttons repeat, faster and faster (0x45f25 / 0x4605a);
// pressed on the chart and moved more than 4 pixels, the view turns with the pointer.
void astro_hold(Astro& a, int x, int y, int clock);
// The button released: pressed on the chart and not dragged, the original's click there (0x443fd).
void astro_release(Astro& a, int x, int y);

// The ship on its way (0x4fe29, each tick on the bridge and in astrogation): moves it along its course
// and arrives. Returns the trigger to set on arrival (8 at a starbase, 10 at a star system), else 0.
int travel_tick(std::vector<std::uint8_t>& state, int clock);
// 0x63a60: the time a journey takes at a speed (warp x 100, or impulse 1..10): years, months, days,
// hours, minutes, seconds; `units` is light years x 87600000 plus the time inside the systems.
std::array<int, 6> travel_time(int speed, double units);
// 0x4828f after the loop: the view's state back into the ship's state.
void close_astro(Astro& a);

}  // namespace afu::astro
