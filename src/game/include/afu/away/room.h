// The away-team screen ("room") in the native engine: walk regions, sprite actors and drawing.
// Behaviour follows the original (objects/regions.cpp, newobj/screen.cpp, lib/sprite.cpp); original
// addresses are given at each function.
#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "afu/sprite/player.h"
#include "afu/sprite/render.h"

namespace afu::away {

// ---------------------------------------------------------------- walk regions (stWWWSSS.scr)
// The file: i16 count, then per region an i32 id and an i32 offset of its polygon. A polygon starts
// with 4 bytes (byte 0: the region's initial state, byte 3: vertex count), then vertices of three i16:
// x, y and the size (in 1/256) a character has standing at that vertex.
struct Vertex { int x = 0, y = 0, size = 0; };
struct Region {
  std::int32_t id = 0;
  std::uint8_t state = 0;  // 1: walkable (scripts can change it)
  std::vector<Vertex> polygon;
};
std::optional<std::vector<Region>> parse_regions(std::span<const std::uint8_t> file);

// 0x3f3e4: is (x, y) inside the polygon (even-odd rule, the original's integer arithmetic)?
bool contains(const Region& r, int x, int y);
// 0x3f511: the region at (x, y). mode 0: walkable regions only; 1: walkable first, else one in state
// 0; 2: like 1, then searches outwards up to 10 pixels. nullptr if none.
const Region* region_at(const std::vector<Region>& regions, int x, int y, int mode);
// 0x3f888: the size at (x, y) on the plane through the polygon's vertices (x, y, size).
int plane_size(const Region& r, int x, int y);
// 0x3fa61: size (1/256) for a character standing at (x, y): from the region found with `mode`,
// limited to 2..300, 256 above 300; 256 when the screen has no regions; nullopt when no region is found.
std::optional<int> size_at(const std::vector<Region>& regions, int x, int y, int mode, std::int32_t* region_id = nullptr);

// ---------------------------------------------------------------- sprite actors
// Sprite files loaded once and shared; data pointers (see afu/sprite/player.h) are file << 24 | offset.
class SpriteBank : public sprite::PictureSource {
 public:
  explicit SpriteBank(std::vector<std::filesystem::path> folders) : folders_(std::move(folders)) {}
  // Loads `name` (e.g. "RIKER.SPR", any case); returns its file number or -1.
  int load(const std::string& name);
  std::span<const std::uint8_t> file(int n) const { return files_[std::size_t(n)]; }
  std::uint8_t data8(std::uint32_t p) const;
  std::uint32_t data32(std::uint32_t p) const;
  const sprite::Picture* picture(std::uint32_t data) override;

 private:
  std::vector<std::filesystem::path> folders_;
  std::vector<std::vector<std::uint8_t>> files_;
  std::vector<std::string> names_;
  std::vector<std::pair<std::uint32_t, std::unique_ptr<sprite::Picture>>> pictures_;
};

struct Actor {
  std::vector<std::uint8_t> s = std::vector<std::uint8_t>(sprite::spr::kSize);  // the sprite structure
  std::int32_t depth = 0;    // window +0x10: drawn from high to low (-y for things on the floor)
  std::int32_t object = -1;  // the game object it shows (-1 none)
};

// 0x23ce6: a new actor for sprite file `file` (its script prepared, nothing shown yet).
Actor make_actor(SpriteBank& bank, int file, std::int32_t clock);
// 0x2421e: puts the actor's anchor at (x, y) (320, 240 if either is below 1).
void move_to(Actor& a, int x, int y);
// 0x24749: size in 1/256 (outside 1..255: unscaled).
void set_size(Actor& a, int size);
// 0x24492: starts animation `index` of the sprite's LIST (ignored if missing or already running).
void start_animation(SpriteBank& bank, Actor& a, int index);
// 0x24090: hides the actor.
void hide(Actor& a);

// ---------------------------------------------------------------- the screen
struct Room {
  std::vector<std::uint8_t> background;  // 640x480 palette indices
  std::vector<Region> regions;
  std::vector<Actor> actors;
  std::int32_t clock = 0;  // game clock (ticks)
  std::uint32_t rand_state = 1;
};

// 0x2678a (animation part): runs every actor's script that is due.
void update(Room& room, SpriteBank& bank);
// Background, then actors from the highest depth to the lowest (the original's window order).
void draw(Room& room, SpriteBank& bank, sprite::Canvas& canvas);

}  // namespace afu::away
