// The away-team screen's control panel (the bottom 80 rows): awayteam.mrg pictures, the four action
// buttons (look, use, talk, walk), the selected crew member's portrait and the carried items.
// Layout found by locating each awayteam.mrg picture in the original's screen (Gatekeeper screen):
//   0 whole panel at (0,400); 1/2 computer button (0,421) normal/lit; 13/14 look (108,424);
//   19/20 use (148,424); 17/18 talk (108,451); 15/16 walk (148,451) (second picture: selected);
//   12 empty item slot; item slots at x 242, 296, 350 (left) and 474, 528, 582 (right), y 427, 52x48;
//   portrait window (50,426)-(98,477).
#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "afu/away/load.h"
#include "afu/bitmaps.h"
#include "afu/sprite/render.h"

namespace afu::away {

enum class Mode { Look, Use, Talk, Walk };

struct Panel {
  std::vector<IndexedBitmap> pictures;  // awayteam.mrg
  Mode mode = Mode::Walk;
  std::optional<Actor> portrait;        // small head of the selected crew member (SMHD….SPR)
  std::vector<Actor> items;             // carried items shown in the slots
  // health bar (0x36e54) right of the portrait: percent of full health and of the stun level
  int health = 100, stun = 0;
  bool show_health = false;
  // phaser bar (410,401)-(639,420): dark (picture 22) without a phaser; with one, a blinking marker
  // (pictures 3, 4, 5; 0x3898c) over setting slot 0..15 (0x38a00: x = 412 + 14 * slot, y = 403)
  bool has_phaser = false;
  int phaser_slot = 0;
  int blink = 0;
  // inventory arrows (left (413,427) pictures 9/10/11, right (438,427) 6/7/8): dim when nothing to scroll
  bool can_scroll = false;          // (kept) any arrow lit
  bool left_lit = false, right_lit = false;
};

// Draws a .mrg picture (index 13 transparent).
void blit(sprite::Canvas& c, const IndexedBitmap& b, int x, int y);
// A still sprite (animation 0x4e) anchored at its bottom centre (x, y).
std::optional<Actor> make_static(LoadedRoom& r, const std::string& file, int x, int y);
// A crew member's small head (SMHD….SPR), anchored at (x, y).
std::optional<Actor> make_portrait(LoadedRoom& r, int who, int x, int y);
// Loads awayteam.mrg; nullopt if missing.
std::optional<Panel> load_panel(LoadedRoom& r);
// Shows `who`'s portrait (Picard, Riker, Data, Troi, Worf, Crusher, La Forge).
void set_portrait(Panel& p, LoadedRoom& r, int who);
// Puts an item in the next free slot (its sprite file, e.g. "TRICRDR.SPR").
void add_item(Panel& p, LoadedRoom& r, const std::string& sprite_file);
// Runs the portrait's and items' animations.
void update(Panel& p, LoadedRoom& r);
void draw(Panel& p, LoadedRoom& r, sprite::Canvas& c);
// The phaser setting slot (0..15) under a click in the phaser bar, -1 if none (0x38a00).
int phaser_slot_at(int x, int y);
// A click in the panel: selects an action button. true if the click hit something of the panel.
bool click(Panel& p, int x, int y);

}  // namespace afu::away
