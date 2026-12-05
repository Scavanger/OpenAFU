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
};

// Loads awayteam.mrg; nullopt if missing.
std::optional<Panel> load_panel(LoadedRoom& r);
// Shows `who`'s portrait (Picard, Riker, Data, Troi, Worf, Crusher, La Forge).
void set_portrait(Panel& p, LoadedRoom& r, int who);
// Puts an item in the next free slot (its sprite file, e.g. "TRICRDR.SPR").
void add_item(Panel& p, LoadedRoom& r, const std::string& sprite_file);
// Runs the portrait's and items' animations.
void update(Panel& p, LoadedRoom& r);
void draw(Panel& p, LoadedRoom& r, sprite::Canvas& c);
// A click in the panel: selects an action button. true if the click hit something of the panel.
bool click(Panel& p, int x, int y);

}  // namespace afu::away
