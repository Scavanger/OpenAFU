// SPDX-License-Identifier: GPL-3.0-or-later
// Builds an away-team screen natively from the game files (background, walk regions, the screen's
// objects and their sprites, the away team), runs the animations for a while and writes pictures.
//
// usage: afu-away-room GAMEDIR WORLD SCREEN SECONDS out.ppm [crew]
//   crew: "name:x:y,..." with name one of riker data troi laforge worf crusher picard
//   objects: AFU_ACTIVE="id,id,..." (hex) overrides which of the screen's objects are active
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <sstream>
#include <string>

#include "afu/away/room.h"
#include "afu/background.h"
#include "afu/file_io.h"
#include "afu/palette.h"
#include "afu/records.h"

namespace fs = std::filesystem;

namespace {

std::int16_t i16(std::span<const std::uint8_t> s, std::size_t at) { std::int16_t v; std::memcpy(&v, &s[at], 2); return v; }
std::int32_t i32(std::span<const std::uint8_t> s, std::size_t at) { std::int32_t v; std::memcpy(&v, &s[at], 4); return v; }

std::optional<std::vector<std::uint8_t>> find_file(const fs::path& dir, const std::string& name) {
  std::string want = name;
  for (char& c : want) c = char(std::tolower(static_cast<unsigned char>(c)));
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(dir, ec)) {
    std::string n = e.path().filename().string();
    for (char& c : n) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (n == want) return afu::read_file(e.path());
  }
  return std::nullopt;
}

void write_ppm(const std::string& path, const afu::sprite::Canvas& c, const afu::FullPalette& pal) {
  std::FILE* f = std::fopen(path.c_str(), "wb");
  std::fprintf(f, "P6\n640 480\n255\n");
  for (std::uint8_t v : c.pixels) {
    const std::uint8_t rgb[3] = {pal[v].r, pal[v].g, pal[v].b};
    std::fwrite(rgb, 1, 3, f);
  }
  std::fclose(f);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 6) {
    std::fprintf(stderr, "usage: %s GAMEDIR WORLD SCREEN SECONDS out.ppm [crew]\n", argv[0]);
    return 2;
  }
  const fs::path dir = argv[1];
  const int world = std::atoi(argv[2]), screen = std::atoi(argv[3]);
  const double seconds = std::atof(argv[4]);
  char name[32];

  // background and palette
  auto pal_file = find_file(dir, "standard.pal");
  std::snprintf(name, sizeof name, "sb%03d%03d.scr", world, screen);
  auto bg_file = find_file(dir, name);
  auto global = pal_file ? afu::parse_half_palette(*pal_file) : std::nullopt;
  auto bg = (bg_file && global) ? afu::parse_background(*bg_file, *global) : std::nullopt;
  if (!bg) { std::fprintf(stderr, "no background %s\n", name); return 2; }
  afu::away::Room room;
  room.background.assign(640 * 480, 0);
  std::copy(bg->pixels.begin(), bg->pixels.end(), room.background.begin());

  // walk regions
  std::snprintf(name, sizeof name, "st%03d%03d.scr", world, screen);
  if (auto f = find_file(dir, name)) {
    if (auto r = afu::away::parse_regions(*f)) room.regions = *r;
  }
  std::printf("%zu walk regions\n", room.regions.size());

  // sprite names (sprite.lst: u32 count, then that many zero-terminated names in index order)
  std::vector<std::string> sprite_names;
  if (auto f = find_file(dir, "sprite.lst"); f && f->size() >= 4) {
    const std::uint32_t count = std::uint32_t(i32(*f, 0));
    std::string cur;
    for (std::size_t k = 4; k < f->size() && sprite_names.size() < count; ++k) {
      if ((*f)[k] == 0) { sprite_names.push_back(cur); cur.clear(); }
      else cur += char((*f)[k]);
    }
  }
  afu::away::SpriteBank bank({dir});

  // the screen's objects (w<WW><SS>obj.bst lists them; each o_XXXXXX.bst header holds the object)
  std::set<std::int32_t> active_override;
  if (const char* act = std::getenv("AFU_ACTIVE")) {
    std::stringstream ss(act);
    for (std::string t; std::getline(ss, t, ',');) active_override.insert(std::int32_t(std::stoul(t, nullptr, 16)));
  }
  std::snprintf(name, sizeof name, "w%02x%02xobj.bst", world, screen);
  auto list = find_file(dir, name);
  if (!list) { std::fprintf(stderr, "no %s\n", name); return 2; }
  for (std::size_t at = 0; at + 0x128 <= list->size(); at += 0x128) {
    const std::int32_t id = i32(*list, at + 2);
    std::snprintf(name, sizeof name, "o_%06x.bst", id);
    auto of = find_file(dir, name);
    if (!of) continue;
    auto obj = afu::parse_object_file(*of);
    if (!obj) continue;
    const auto& h = obj->header;
    const bool active = active_override.empty() ? (h[0x04] & 0x20) != 0 : active_override.count(id) != 0;
    const int sprite_index = i16(h, 0x0e), x = i32(h, 0x10), y = i32(h, 0x14);
    const char* oname = reinterpret_cast<const char*>(&h[0x48]);
    std::printf("object %06x %-22s at %4d,%4d sprite %4d %s%s\n", id, oname, x, y, sprite_index,
                sprite_index >= 0 && sprite_index < int(sprite_names.size()) ? sprite_names[std::size_t(sprite_index)].c_str() : "-",
                active ? "" : "  (inactive)");
    if (!active || sprite_index < 0 || sprite_index >= int(sprite_names.size())) continue;
    const int file = bank.load(sprite_names[std::size_t(sprite_index)] + ".SPR");
    if (file < 0) continue;
    // newobj/screen.cpp 0xa1c49: create, place, size from the region, animation 0x4e, depth -y
    afu::away::Actor a = afu::away::make_actor(bank, file, room.clock);
    a.object = id;
    if (x != -1 && y != -1) afu::away::move_to(a, x, y);
    std::int32_t region = -1;
    const int size = afu::away::size_at(room.regions, x, y, 2, &region).value_or(0);
    afu::away::set_size(a, size);
    if (x == -1 || y == -1) afu::away::start_animation(bank, a, 0x4e);
    else {
      afu::away::move_to(a, x, y);
      afu::away::start_animation(bank, a, 0x4e);
    }
    // depth: the object's own value (header +0x24) when it has one, else -y
    a.depth = i32(h, 0x24) != -1 ? -i32(h, 0x24) : -y;
    room.actors.push_back(std::move(a));
  }

  // the away team
  const std::map<std::string, int> crew_sprites = {{"picard", 0}, {"riker", 1}, {"data", 2}, {"troi", 3},
                                                   {"worf", 4}, {"crusher", 5}, {"laforge", 6}};
  if (argc > 6) {
    std::stringstream ss(argv[6]);
    for (std::string t; std::getline(ss, t, ',');) {
      const auto c1 = t.find(':'), c2 = t.find(':', c1 + 1);
      const std::string who = t.substr(0, c1);
      const int x = std::atoi(t.substr(c1 + 1, c2 - c1 - 1).c_str()), y = std::atoi(t.substr(c2 + 1).c_str());
      auto it = crew_sprites.find(who);
      if (it == crew_sprites.end() || it->second >= int(sprite_names.size())) continue;
      const int file = bank.load(sprite_names[std::size_t(it->second)] + ".SPR");
      if (file < 0) continue;
      afu::away::Actor a = afu::away::make_actor(bank, file, room.clock);
      std::int32_t region = -1;
      const auto size = afu::away::size_at(room.regions, x, y, 2, &region);
      afu::away::set_size(a, size.value_or(256));
      afu::away::move_to(a, x, y);
      afu::away::start_animation(bank, a, 0x4e);
      a.depth = -y;
      a.object = it->second;  // crew object ids are their sprite numbers (Riker 1, Data 2, Troi 3, La Forge 6)
      a.crew = true;
      a.obj_x = x;
      a.obj_y = y;
      a.width = 0;
      std::printf("crew %-8s at %d,%d: region %x, size %d/256\n", who.c_str(), x, y, unsigned(region), size.value_or(-1));
      room.actors.push_back(std::move(a));
    }
  }

  // AFU_WALK="who:x:y": that crew member walks there (the path is printed)
  if (const char* wk = std::getenv("AFU_WALK")) {
    const std::string t = wk;
    const auto c1 = t.find(':'), c2 = t.find(':', c1 + 1);
    const std::string who = t.substr(0, c1);
    const int x = std::atoi(t.substr(c1 + 1, c2 - c1 - 1).c_str()), y = std::atoi(t.substr(c2 + 1).c_str());
    const int id = crew_sprites.count(who) ? crew_sprites.at(who) : -1;
    for (afu::away::Actor& a : room.actors) {
      if (a.object != id) continue;
      for (afu::away::Actor& o : room.actors)  // widths as the sprites show them
        if (o.crew) o.width = std::int16_t(o.s[afu::sprite::spr::kShownW] | o.s[afu::sprite::spr::kShownW + 1] << 8);
      auto pts = afu::away::find_path(room, a, id, a.obj_x, a.obj_y, x, y);
      std::printf("path for %s to %d,%d:\n", who.c_str(), x, y);
      for (const auto& p : pts) std::printf("  %d %d dir %d region %x\n", p.x, p.y, p.direction, unsigned(p.region & 0xffff));
      afu::away::walk_to(room, bank, a, id, x, y);
    }
  }
  // run: the game clock goes up 4 per timer tick at 72.8 Hz (about 291 per second)
  afu::sprite::Canvas canvas;
  const int steps = int(seconds * 72.8);
  for (int k = 0; k < steps; ++k) {
    room.clock += 4;
    afu::away::update(room, bank);
    // AFU_FRAMES=prefix: a picture every 5 ticks (prefix0000.ppm, ...)
    if (const char* fr = std::getenv("AFU_FRAMES"); fr && k % 5 == 0) {
      afu::away::draw(room, bank, canvas);
      char fn[256];
      std::snprintf(fn, sizeof fn, "%s%04d.ppm", fr, k / 5);
      write_ppm(fn, canvas, bg->palette);
    }
    if (std::getenv("AFU_TRACE") && k % 73 == 0)
      for (const afu::away::Actor& a : room.actors)
        if (a.crew && a.path)
          std::printf("t=%5.2fs actor %d at %d,%d size %d anim %d point %d\n", k / 72.8, a.object, a.obj_x, a.obj_y,
                      int(a.s[afu::sprite::spr::kScale] | a.s[afu::sprite::spr::kScale + 1] << 8),
                      int(std::int32_t(a.s[afu::sprite::spr::kListIndex] | a.s[afu::sprite::spr::kListIndex + 1] << 8)), a.path->index);
  }
  afu::away::draw(room, bank, canvas);
  write_ppm(argv[5], canvas, bg->palette);
  std::printf("%zu actors, clock %d\n", room.actors.size(), room.clock);
  return 0;
}
