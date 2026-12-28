// SPDX-License-Identifier: GPL-3.0-or-later
// The bridge (bridge/bridge.cpp 0x61d75 and its window handlers): bridge.rm, the crew at their stations,
// the doors, the panel (status line, sensor records, VIEWSCREEN, the computer button) and the places to
// click (stations, crew, doors). The ship's position comes from the astro save block (0x42ffe).
#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "afu/away/load.h"
#include "afu/away/room.h"
#include "afu/away/speech.h"
#include "afu/bitmaps.h"
#include "afu/sprite/render.h"

namespace afu::bridge {

// A place to click (table 0x160a94: name, object, x, y, w, h, code, window, depth).
struct Hotspot {
  const char* name;
  std::int32_t object;
  int x, y, w, h;
  int code;  // 2 comms, 4 astrogation, 5 computer, 7 tactical, 0x30 lounge, 0x31 turbolift, 0x32 replay, 0x33.. talk
};
extern const std::array<Hotspot, 11> kHotspots;

// The ship's travel state (the astro save block, 0x210764).
struct ShipState {
  bool travelling = false;             // +0xc
  std::int32_t warp = 0;               // +0x10
  std::int32_t x = 0, y = 0, z = 0;    // +0x14
  std::string destination;             // +0x7c
  bool at_warp_picture = false;        // +0x23e == 0 while travelling: the warp picture (0x30b)
  bool impulse = false;                // +0x23e: the journey is at impulse
  float progress = 0;                  // +8: how much of the journey is done
  std::int32_t length = 0;             // +0x240: the journey's length in light years
  std::int16_t system = -1;            // +0x5e: the star system the ship is at (-1: open space)
};
ShipState parse_ship_state(const std::vector<std::uint8_t>& astro_block);
inline int sector_of(const ShipState& s) { return s.x / 20 + (s.y / 20) * 8 + (s.z / 20) * 64; }  // 0x625c7

// A sensor record (bridge/sensor.cpp 0x652ec, save block 5): the panel's list.
struct SensorRecord {
  std::string title, text;
  bool has_text = true;                // +4 set: a text follows the title (it may be empty)
  std::uint16_t kind = 0;              // +0xa: 0x10 with a place
  std::array<std::int16_t, 5> place{}; // +0x1c..+0x24
  std::vector<std::uint8_t> raw;       // as saved
};
std::vector<SensorRecord> parse_sensor_records(const std::vector<std::uint8_t>& block);
// 0x65544 writing: a 0 byte, then for each record its size, header, title and text (each ending in 0)
std::vector<std::uint8_t> build_sensor_block(const std::vector<SensorRecord>& records);

struct BridgeScreen;
// The destination as it is shown: in the language pack's language, looked up by its whole name when a record has it
// (the ship's state keeps only 19 letters).
std::string shown_destination(const BridgeScreen& b);

struct BridgeScreen {
  std::vector<IndexedBitmap> transp, sensor;      // transp.mrg, sensor.mrg
  std::optional<Font> font;                       // font2.fon (the panel's blue writing)
  std::optional<Font> lit;                        // font3.fon (a menu row under the pointer)
  std::vector<std::string> sectors;               // sector.ast
  ShipState ship;
  std::vector<SensorRecord> records;
  int list_offset = 0;                            // 0x2109bc
  int hover = -1;                                 // the place under the pointer
  std::string status;                             // 0x5f459: its name
  bool viewscreen = false;                        // the main viewer fills the screen (0x5f5b1)
  int pressed = -1;                               // panel button held: 0 computer, 1 viewscreen, 2 up, 3 down
  std::int32_t pressed_until = 0;
  int crew_actor[5] = {-1, -1, -1, -1, -1};       // index in room.actors
  int lounge_door = -1, lift_door = -1, advice = -1;
  int view_frame = -1, view_scan = -1, view_space = -1;
  bool show_ly = false;                           // the status line shows LY instead of WARP (0x625c7)
  bool dest_seen = false;                         // 0x21096a: the destination has been shown
  std::vector<std::uint8_t> saved_background;     // bridge.rm while the viewer is on
  FullPalette saved_palette{};                     // and its colours (the viewer's pictures bring their own)
  // a conversation on the viewscreen (bridge/viewscr.cpp 0x63278): viewscr.rm, viewscan.spr and the
  // one called; the bridge's picture, colours and sprites come back afterwards
  struct ViewTalk {
    bool on = false;
    std::int32_t object = -1;    // who is on the screen (0x102f68)
    int target = -1, scan = -1;  // their sprite, viewscan.spr
    FullPalette palette;
    std::vector<std::uint8_t> background;
    std::vector<int> hidden;     // the bridge sprites put away
  } talk;
};

// writing positions found against the original's screens
inline constexpr int kTextX = 4, kTextY = 4, kRowX = 0, kRowY = 0, kStatusX = 0, kStatusY = 0;
inline constexpr int kMenuTextDx = 4, kMenuTextDy = 0;  // the writing inside a menu row

// Sets up the bridge in a ship room (load_ship_room("bridge.rm")): crew, doors, advice sprite, panel art.
bool open_bridge(BridgeScreen& b, away::LoadedRoom& r, const ShipState& ship, std::vector<SensorRecord> records);
// The place under (x, y) (bridge shown only), or -1.
int hotspot_at(const BridgeScreen& b, int x, int y);
// The panel button under (x, y): 0 computer, 1 viewscreen, 2 list up, 3 list down, 10..12 list rows; -1.
int panel_at(const BridgeScreen& b, int x, int y);
// Draws the panel's pictures and writing over the room.
void draw_panel(sprite::Canvas& c, BridgeScreen& b, away::LoadedRoom& r, std::int32_t clock);
// 0x5f5b1: the main viewer on or off.
void toggle_viewscreen(BridgeScreen& b, away::LoadedRoom& r, std::int32_t ship_frame);
// Where the viewer's frame (viewscr.spr) is open: 640 x 364, 255 inside, the edge softened over a pixel. Empty
// if the picture is missing. box: the opening's bounds (x0, y0, x1, y1; the ends exclusive).
std::vector<std::uint8_t> viewer_opening(away::SpriteBank& bank, std::array<int, 4>& box);
// The sky of a viewer picture (640 x 364, its colours): the part of `opening` around the ship, station or glow it shows.
// Painted stars, small bright spots on their own, belong to the sky.
std::vector<std::uint8_t> viewer_sky(std::span<const std::uint8_t> picture, const FullPalette& colours,
                                     std::span<const std::uint8_t> opening);
// 0x63278: the viewscreen for a conversation with `object`; `picture` is its sprite.lst index (object
// i16 +0xe) or, for none (-1 / -2), the space picture (0x634ee)
bool open_view_talk(BridgeScreen& b, away::LoadedRoom& r, std::int32_t object, int picture, std::int32_t ship_frame);
void close_view_talk(BridgeScreen& b, away::LoadedRoom& r);
// Another room of the ship over the bridge (holodeck.rm, transp.rm): its 128 colours and picture
// (0x1499c), the bridge's sprites put away; end_ship_room brings the bridge back.
struct ShipRoom {
  bool on = false;
  FullPalette palette;
  std::vector<std::uint8_t> background;
  std::vector<int> hidden;
};
bool begin_ship_room(ShipRoom& s, away::LoadedRoom& r, const std::string& rm);
// main/shiploop.cpp 0x1319a: brdgtitl.spr (depth -100) over the bridge at the start of a game; it goes when the
// bridge is left or the viewer turned on (0x61d75, 0x5f5b1). Returns its actor (-1 none).
int add_title(away::LoadedRoom& r);
void remove_title(away::LoadedRoom& r, int& actor);
void end_ship_room(ShipRoom& s, away::LoadedRoom& r);
// A menu (0x1da38: a framed list at (x, y)); returns the rows' boxes.
std::vector<std::array<int, 4>> draw_menu(sprite::Canvas& c, const away::SpeechArt& art, const Font* lit, int x, int y,
                                          const std::vector<std::string>& items, int hover, std::array<int, 4>* frame = nullptr);

}  // namespace afu::bridge
