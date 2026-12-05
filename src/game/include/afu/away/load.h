// Building an away-team screen from the game files (newobj/screen.cpp, 0xa1c49 for the objects).
#pragma once
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "afu/away/room.h"
#include "afu/palette.h"

namespace afu::away {

// The crew's object ids are their sprite numbers in sprite.lst.
enum Crew { kPicard = 0, kRiker = 1, kData = 2, kTroi = 3, kWorf = 4, kCrusher = 5, kLaForge = 6 };
struct CrewSpot { int who; int x, y; };

struct LoadedRoom {
  Room room;
  std::unique_ptr<SpriteBank> bank;
  FullPalette palette;              // the background's local half + standard.pal
  std::vector<std::string> sprite_names;
  std::vector<std::string> log;     // what was placed (for tools)
  std::vector<std::filesystem::path> folders;  // where the game files are
};

// Finds a file by name in the folders (any letter case).
std::optional<std::vector<std::uint8_t>> find_game_file(const std::vector<std::filesystem::path>& folders, const std::string& name);

// Loads world/screen: background sbWWWSSS.scr, regions stWWWSSS.scr, the active objects of wWWSSobj.bst
// with their sprites, and the away team at the given spots. `active`: object ids to treat as active
// (empty: the objects' own flags). objects=false: leave them out (the script system sets them up). nullopt if the background is missing.
std::optional<LoadedRoom> load_room(const std::vector<std::filesystem::path>& folders, int world, int screen,
                                    const std::vector<CrewSpot>& crew, const std::vector<std::int32_t>& active = {}, bool objects = true);

// Adds a crew member standing at (x, y) (size from the region there, standing animation 0x4e).
void add_crew(LoadedRoom& r, int who, int x, int y);

}  // namespace afu::away
