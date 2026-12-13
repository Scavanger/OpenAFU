// SPDX-License-Identifier: GPL-3.0-or-later
// savegame.0 for a new game; see afu/away/new_game.h.
#include "afu/away/new_game.h"

#include <cctype>
#include <cstring>

#include "afu/away/load.h"
#include "afu/away/savegame.h"
#include "afu/away/script_host.h"
#include "afu/engineering/systems.h"
#include "afu/maps.h"

namespace afu::away {

namespace {

void put32(std::vector<std::uint8_t>& b, std::uint32_t v) {
  const std::uint8_t* p = reinterpret_cast<const std::uint8_t*>(&v);
  b.insert(b.end(), p, p + 4);
}
void put16(std::vector<std::uint8_t>& b, std::uint16_t v) {
  const std::uint8_t* p = reinterpret_cast<const std::uint8_t*>(&v);
  b.insert(b.end(), p, p + 2);
}
void w16(std::vector<std::uint8_t>& b, std::size_t at, std::uint16_t v) { std::memcpy(&b[at], &v, 2); }
void w32(std::vector<std::uint8_t>& b, std::size_t at, std::uint32_t v) { std::memcpy(&b[at], &v, 4); }
std::string lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}
std::int16_t r16(const std::vector<std::uint8_t>& b, std::size_t at) { std::int16_t v; std::memcpy(&v, &b[at], 2); return v; }

}  // namespace

std::vector<std::uint8_t> build_new_game(const std::vector<std::filesystem::path>& folders, std::int32_t clock, int difficulty, std::string* error) {
  auto fail = [&](const std::string& why) {
    if (error) *error = why;
    return std::vector<std::uint8_t>{};
  };
  auto file = [&](const char* name) { return find_game_file(folders, name); };
  std::array<std::vector<std::uint8_t>, 9> blocks;

  // The Enterprise (0x13c99: 0x70513(0), then Geordi's preset for level 4, 0x7a2cc(4))
  engineering::ShipSystems ship = engineering::new_ship(clock);
  const auto level4 = file("level4.dat");
  if (!level4) return fail("level4.dat is missing");
  engineering::apply_level(ship, *level4, 4);
  ship.delegate = ship.saved_delegate = difficulty == 2 ? 0 : 1;  // 0x6a934: the engineering panel (+0xac)
  ship.a4_75 = difficulty < 1 ? 1 : 0;                            // 0x8117b: the combat record (+0x75)

  // 0: the computer (0x1319a: 0x54d35 copies 0x21c bytes of COMPSTAT to computer +300; the file is shorter,
  // and what lies after it in the original's memory is nothing the game set: left zero here)
  const auto compstat = file("compstat");
  if (!compstat) return fail("COMPSTAT is missing");
  blocks[0].assign(0x21c, 0);
  std::memcpy(blocks[0].data(), compstat->data(), std::min<std::size_t>(compstat->size(), 0x21c));

  // 1: astrogation (0x42f76 loads ast_stat.dat; 0x501e4 puts the ship in its first place; the save writer
  // 0x42ffe puts the selection, none yet, at +0x244)
  const auto ast = file("ast_stat.dat");
  if (!ast || ast->size() < 0x6e2) return fail("ast_stat.dat is missing");
  std::vector<std::uint8_t>& a = blocks[1];
  a = *ast;
  w32(a, 0x14, 0x5a);
  w32(a, 0x18, 0x5a);
  w32(a, 0x1c, 0x5a);
  w16(a, 0x5c, 0x124);
  for (std::size_t at : {0x5e, 0x60, 0x62, 0x64, 0x66, 0x6a}) w16(a, at, 0xffff);
  a[0xc] = 0;
  const float one = 1.0f;
  std::memcpy(&a[4], &one, 4);
  {  // 0x5e078(sector): with sensors above 34% every system and thing of that sector is charted
    const int sector = r16(a, 0x5c);
    if (engineering::sensors(ship) > 0x22 && a.size() >= 0x2e0 + std::size_t(sector + 2) * 2) {
      const std::int16_t first = r16(a, 0x2e0 + std::size_t(sector) * 2), end = r16(a, 0x2e2 + std::size_t(sector) * 2);
      for (int id = first; id < end; ++id)
        if (0x6e2 + std::size_t(id) * 2 < a.size()) a[0x6e2 + std::size_t(id) * 2] |= 1;
    }
  }
  for (std::size_t at = 0x244; at < 0x250; at += 2) w16(a, at, 0xffff);

  // 2: the films seen (0x19998: a byte per movie.map entry; 0x13c2e marks the opening films seen)
  const auto movie_map = file("movie.map");
  if (!movie_map) return fail("movie.map is missing");
  const auto movies = parse_movie_map(*movie_map, false);
  if (!movies) return fail("movie.map cannot be read");
  blocks[2].assign(movies->size(), 0);
  for (std::size_t k = 0; k < movies->size(); ++k)
    for (const char* seen : {"teaser.fvf", "title.fvf", "shiptour.fvf"})
      if (lower((*movies)[k].file) == seen) blocks[2][k] = 1;

  // 3: no walk regions changed yet (0x3ff9c): the end mark
  put32(blocks[3], 0xffffffff);
  // 4: conversations (0x9d98f): a 0, six counts, nothing in the tables, no replays, three empty lines
  blocks[4].assign(1 + 6 * 4 + 4 + 3 * 0xe, 0);
  // 5: no sensor records (0x65544): a 0
  blocks[5].assign(1, 0);

  // 6: the world, written by the save itself below; its other parts as the start-up leaves them (0xaaa9c)
  // 7: the space block (0x81ab1)
  blocks[7] = engineering::space_block(ship);
  // 8: the loader block (0x9e025): where the choice list (400, 300) and the speech box (100, 300) go, the
  // 0x20 bytes at 0x211568, no autowarp, one warp-out film shown, the phaser bar's slot
  {
    std::vector<std::uint8_t>& l = blocks[8];
    put32(l, 0); put16(l, 400); put16(l, 300);
    put32(l, 1); put16(l, 100); put16(l, 300);
    put32(l, 2); l.insert(l.end(), 0x20, 0);
    put32(l, 3); put32(l, 0);
    put32(l, 4); l.push_back(1);
    put32(l, 5); put32(l, 0);
    put32(l, 0xffffffff);
  }

  // The world record as 0xaaa9c leaves it, in the diff block's form (0xad94e): no diffs, the world fields,
  // no events, the three object lists empty, no members, then +0x60.., no active triggers, no lines.
  SaveGame s;
  s.blocks = blocks;
  s.clock = clock;
  s.world_flag = 0;
  s.phaser_setting = 0;
  s.current = -1;
  s.world4 = -1, s.screen = -1, s.sector = -1, s.world28 = -1, s.world2c = -1, s.world30 = -1, s.world34 = -1, s.world38 = -1;
  s.choice_x = 400, s.choice_y = 300, s.speech_x = 100, s.speech_y = 300;
  s.warp_films = 1;
  {
    std::vector<std::uint8_t>& t = s.tail;
    t.push_back(0xff);                       // +0x60
    put32(t, 0xffffffff);                    // +0x64
    for (int k = 0; k < 3; ++k) put32(t, 0xffffffff);  // +0x68 +0x6c +0x70
    t.push_back(0);                          // +0xb8
    put32(t, 0xffffffff);                    // the object at +0xbc: none
    put32(t, 0xffffffff);                    // +0xc4
    put32(t, 0xffffffff);                    // +0xc0
    put32(t, 0xffffffff);                    // +0xc8
    put32(t, 0xffffffff);                    // +0xcc
    put32(t, 0);                             // +0xe4
  }
  {  // the save's own block 6 for load_save: empty lists
    std::vector<std::uint8_t>& b = s.blocks[6];
    b.clear();
    put32(b, 0x01010101); put32(b, std::uint32_t(clock)); put32(b, 0xffffffff);
  }

  // The crew and the inventory (0xa248e), then the ship's sector (0x1319a: world +0x24 = 0x5f), then the
  // save itself writes block 6 and takes the others as they are.
  LoadedRoom room;
  room.folders = folders;
  ScriptHost host(room, 0, 0);
  host.load_save(s);
  host.load_crew_and_inventory();
  host.set_world_i32(0x24, 0x5f);
  std::vector<std::uint8_t> out = host.save_file();
  if (out.empty()) return fail("the new game could not be written");
  return out;
}

}  // namespace afu::away
