// SPDX-License-Identifier: GPL-3.0-or-later
// The transporter room (bridge/transprm.cpp 0x696db): transp.rm, four pads, the crew who can go
// (right list) and the ship's equipment (left list), the kit to take (bottom), the map of the
// beam-down location (tmaps.spr), the energize sliders and the door back to the turbolift.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "afu/away/room.h"
#include "afu/bitmaps.h"
#include "afu/sprite/render.h"

namespace afu::away {
struct LoadedRoom;
}

namespace afu::bridge {

// What the room needs from the game.
struct TransporterIo {
  std::function<std::string(std::int32_t)> name;                  // object +0x48
  std::function<bool(std::int32_t, int&, int&)> health;           // percent of full health, of the stun level
  std::function<void(const std::string&)> voice;                  // 0x43197: a voice file
  std::function<bool()> voice_busy;
};

struct TransporterItem {
  std::int32_t id = -1;
  int icon = -1;  // its icon (0x1cb23), an actor of the stage; -1 none
};

// A pad (0x160f6c + 0x20 * pad): who stands on it (+0x14), who is walking off it (+0x18), the sprite
struct TransporterPad {
  std::int32_t on = -1, leaving = -1;
  int actor = -1;
  bool walking_in = false;
};

struct Transporter {
  bool open = false;
  away::Room stage;                      // the room's sprites (crew, doors, icons, the map)
  std::vector<IndexedBitmap> pics;       // transp.mrg
  std::vector<TransporterItem> crew;     // 0x210a80: who can go (a84 top, a88 selected)
  std::vector<TransporterItem> equip;    // 0x210a90: the ship's equipment (a98 top, a9c selected)
  std::vector<TransporterItem> kit;      // 0x210aa8: what goes down (aa0 first shown)
  std::vector<TransporterItem> team;     // 0x210aac: who stands on the pads
  int crew_top = 0, crew_sel = 0, equip_top = 0, equip_sel = 0, kit_top = 0;
  int focus = 0x10b;                     // 0x161318: 0x10b the crew list, 0x32 the equipment
  std::array<TransporterPad, 4> pads;
  bool med_tricorder = false, med_kit = false;  // 0x210ab8 / abc: moved by the player (Crusher's own stay)
  bool map = false;                      // 0x161320: the map (tmaps.spr) over the lists
  int mission = 0;                       // world +0x34 (-1 read as 0)
  bool locations = false;                // 0x210a40: somewhere to beam down to
  int difficulty = 0;
  // the scan (0x6810a): a line down to the place's y (+2), then across to its x (+3), every 0x14 ticks
  int scan_y = 0, scan_x = 0, target_x = 0, target_y = 0, scan_due = 0;
  bool y_done = false, x_done = false;
  int tmaps = -1, blip = -1, beam_h = -1, beam_v = -1, tdoor = -1, door = -1;  // stage actors
  std::string voice_start;               // a voice to start on the next tick (0x43197(name, 0))
  int door_state = 3;                    // 0x161314: 1 open, 3 closed
  std::uint32_t scan_sound = 0;
  std::vector<std::uint32_t> sounds;     // one-shots to free
  // presses: the last one's clock for double clicks (0x7d ticks); -1 after a double click
  int click_crew = -1000, click_equip = -1000, click_pad = -1000, click_kit = -1000;
  int drag_kind = -1;                    // 0x210ab0: 0 crew list, 1 equipment, 2 a pad, 3 the kit
  int drag_index = -1;                   // 0x16131c
  int press_x = -1, press_y = -1;        // 0x210ab2 / ab4
  bool drag_shown = false;               // 0x210a7c: the icon follows the pointer
  int drag_icon = -1;                    // stage actor (hidden: drawn at the pointer)
  int lever_y = -1;                      // 0x2109dc: where the sliders were pressed
  int pressed = -1;                      // a button held: 0 list up, 1 list down, 2 kit left, 3 kit right
  int voice_pad = -1, voice_index = -1;  // stepping on after the crew member's voice (0x67569)
  std::vector<int> walk_queue;           // pads whose crew walk in once the door is open
  std::vector<int> auto_crew;            // 0x6a559: the mission's crew still to call in
  int auto_pad = -1, auto_frames = 0, auto_last = -1;
  bool auto_energize = false;            // difficulty 0: energize once the place is found
  int energize_y = -1, energize_due = 0; // 0x6955c: the three sliders going up
  std::uint32_t energize_sound = 0;
  int door_menu = 0;                     // 1 the door opening for its menu, 2 the menu up, 3 closing
  int menu_value = -2;
  bool up_off = false, down_off = false;  // the list arrows dimmed (kept from the last list drawing)
  std::function<std::string(std::int32_t)> name_of;
  std::function<bool(std::int32_t, int&, int&)> health_of;
  int result = -1;                       // set when leaving: 0 bridge, 9 engineering, 10 holodeck, 0xb energize
};

// 0x696db up to its window loop. `crew`: world +0x74, `equipment`: world +0x84 as 0x6a163 takes it
// (no communicator, no phaser when the phaser table is empty).
bool open_transporter(Transporter& t, away::LoadedRoom& r, const std::vector<std::int32_t>& crew,
                      const std::vector<std::int32_t>& equipment, int mission, int difficulty, const TransporterIo& io);
// Once per frame: the sprites, the scan, the door, walkers arriving or leaving, the sliders.
void transporter_tick(Transporter& t, away::LoadedRoom& r, const TransporterIo& io);
// Draws everything over transp.rm (fonts: font2 blue, font3 white). Returns true if the dragged
// icon was drawn at the pointer (it replaces the pointer).
bool draw_transporter(sprite::Canvas& canvas, Transporter& t, away::LoadedRoom& r, const Font& blue, const Font& white,
                      int mouse_x, int mouse_y);
void transporter_press(Transporter& t, away::LoadedRoom& r, int x, int y, const TransporterIo& io);
// 0x66058 (the door) and 0x67e6e (the energize lever) on mouse enter: the use pointer, lit (0x3d691(3, 1));
// elsewhere the arrow
bool transporter_lit_pointer(const Transporter& t, int x, int y);
void transporter_move(Transporter& t, away::LoadedRoom& r, int x, int y, bool held);
void transporter_release(Transporter& t, away::LoadedRoom& r, int x, int y);
// Direct choices in the wide console use the room's own list and pad operations.
bool transporter_ready(const Transporter& t);
void transporter_assign(Transporter& t, away::LoadedRoom& r, int pad, int id);
void transporter_transfer(Transporter& t, away::LoadedRoom& r, bool take, int id);
// The door's menu was answered (0 Bridge, 9 Engineering, 10 Holodeck; -2 none).
void transporter_menu_done(Transporter& t, away::LoadedRoom& r, int value);
// 0x696db after the loop: who goes back to the lists (world +0x74 crew, +0x84 equipment; on energize
// +0x7c the team and +0x80 the kit).
// 0x16119c: each mission's crew (difficulty 0 and 1 put them on the pads) and kit (+0x14)
struct MissionKit { std::vector<std::int32_t> crew, kit; };
const MissionKit& mission_kit(int mission);
struct TransporterLists {
  std::vector<std::int32_t> crew, team, kit, equipment;
  std::vector<int> team_pads;  // the pad each of the team stood on (-1 none)
};
// 0x694db: copies of the sprites of those on the pads (pad order) for the beam-out, hidden in the room
std::vector<away::Actor> transporter_pad_sprites(Transporter& t);
TransporterLists close_transporter(Transporter& t, away::LoadedRoom& r);

}  // namespace afu::bridge
