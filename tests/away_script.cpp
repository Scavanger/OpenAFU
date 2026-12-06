#include <functional>
// SPDX-License-Identifier: GPL-3.0-or-later
// Runs the game's script system on the native away-team screen: sets the screen up through object
// setup (0xa7eac), then looks at / talks to / uses every object and prints what happens.
//
// usage: afu-away-script GAMEDIR WORLD SCREEN [who]
#include <cstdio>
#include <algorithm>
#include <cstdlib>
#include <cstring>

#include "afu/away/load.h"
#include "afu/away/script_host.h"
#include "afu/file_io.h"
#include "afu/script/event.h"
#include "afu/sprite/render.h"

using namespace afu;

int main(int argc, char** argv) {
  if (argc < 4) { std::fprintf(stderr, "usage: %s GAMEDIR WORLD SCREEN [who]\n", argv[0]); return 2; }
  int world = std::atoi(argv[2]), screen = std::atoi(argv[3]);
  const int who = argc > 4 ? std::atoi(argv[4]) : away::kRiker;
  (void)who;
  // AFU_SAVE=savegame.N: start from that save (world and screen from the save)
  std::optional<away::SaveGame> save;
  std::vector<away::CrewSpot> crew = {{away::kRiker, 203, 265}, {away::kData, 553, 109}, {away::kTroi, 569, 109}, {away::kLaForge, 583, 107}};
  if (const char* sp = std::getenv("AFU_SAVE")) {
    auto f = afu::read_file(sp);
    if (f) save = away::parse_savegame(*f);
    if (!save) { std::fprintf(stderr, "cannot read save %s\n", sp); return 1; }
    world = save->sector;
    screen = save->screen;
    crew.clear();
    for (const auto& rec : save->objects[0]) {
      std::int32_t id, x, y;
      std::memcpy(&id, &rec[0], 4); std::memcpy(&x, &rec[0x1c], 4); std::memcpy(&y, &rec[0x20], 4);
      crew.push_back({id, x, y});
    }
    std::printf("save: sector %d screen %d, %zu diffs, current %d\n", world, screen, save->diffs.size(), save->current);
  }
  auto r = away::load_room({argv[1]}, world, screen, crew, {}, false);
  if (!r) { std::fprintf(stderr, "no screen\n"); return 1; }
  away::ScriptHost host(*r, world, screen);
  if (save) host.load_save(*save);
  host.runner.auto_answer = true;
  host.tracing = std::getenv("AFU_TRACE") != nullptr;
  host.setup_screen();
  for (auto* o : host.list_objects(0x80)) {
    std::printf("  carried %06x %s frame %d bitmap %d flags %02x\n", unsigned(o->m[0] | o->m[1] << 8 | o->m[2] << 16), (const char*)&o->m[0x48],
                int(std::int16_t(o->m[0xc] | o->m[0xd] << 8)), int(std::int16_t(o->m[0xe] | o->m[0xf] << 8)), o->m[4]);
  }
  if (std::getenv("AFU_OBJECTS"))
    for (auto* o : host.list_objects(0x78))
      std::printf("  room kind %d secs %d %06x %-24s flags %02x screen %d xy %d,%d frame %d bitmap %d\n", int(o->m[0xc9]), int(std::int16_t(o->m[0xd2] | o->m[0xd3] << 8)), unsigned(o->m[0] | o->m[1] << 8 | o->m[2] << 16), (const char*)&o->m[0x48], o->m[4],
                  int(std::int8_t(o->m[0x30])), int(o->m[0x10] | o->m[0x11] << 8), int(o->m[0x14] | o->m[0x15] << 8),
                  int(std::int16_t(o->m[0xc] | o->m[0xd] << 8)), int(std::int16_t(o->m[0xe] | o->m[0xf] << 8)));
  for (auto* o : host.list_objects(0xa8)) {
    std::int32_t due; std::memcpy(&due, &o->m[0x100], 4);
    std::printf("  timed %s secs %d due %d (now %d)\n", (const char*)&o->m[0x48], int(std::int16_t(o->m[0xd2] | o->m[0xd3] << 8)), due, r->room.clock);
  }
  if (const char* out = std::getenv("AFU_SAVEOUT")) {  // write the save as the original would now
    const auto bytes = host.save_file();
    if (std::FILE* f = std::fopen(out, "wb")) { std::fwrite(bytes.data(), 1, bytes.size(), f); std::fclose(f); }
    std::printf("saved %zu bytes to %s\n", bytes.size(), out);
    return 0;
  }
  if (std::getenv("AFU_EXITS"))
    for (auto* o : host.list_objects(0x78))
      if (o->m[0x32] & 1)
        std::printf("  exit %06x %-20s to %d xy %d,%d kind %d\n", unsigned(o->m[0] | o->m[1] << 8 | o->m[2] << 16), (const char*)&o->m[0x48], int(o->m[0x31]),
                    int(o->m[0x10] | o->m[0x11] << 8), int(o->m[0x14] | o->m[0x15] << 8), int(o->m[0xc9]));
  if (std::getenv("AFU_CREW"))
    for (int id = 0; id < 9; ++id)
      if (auto* o = host.object_find(id))
        std::printf("  crew %d flags %02x screen %d region %d health %d stun %d\n", id, o->m[4], int(std::int8_t(o->m[0x30])), int(std::int8_t(o->m[0xc4])), o->phaser ? int(std::int8_t((*o->phaser)[7])) : -99, o->phaser ? int(std::int8_t((*o->phaser)[9])) : -99);
  if (std::getenv("AFU_SCANGEN")) {  // general results that play a movie (+0x14) or a sound animation (+0x16) or misc (+0x1a)
    std::function<void(std::vector<Result>&, const char*)> scan = [&](std::vector<Result>& rs, const char* who) {
      for (auto& x : rs) {
        if (x.image.size() > 0x1b && std::int8_t(x.image[0xb]) == 5) {
          auto i16 = [&](int at) { return int(std::int16_t(x.image[at] | x.image[at + 1] << 8)); };
          std::printf("  GEN %s movie %d anim %d misc %d\n", who, i16(0x14), i16(0x16), i16(0x1a));
        }
        scan(x.choice_a, who); scan(x.choice_b, who);
      }
    };
    for (auto* o : host.loaded_objects()) {
      for (auto& l : o->lists) for (auto& e : l) scan(e.results, (const char*)&o->m[0x48]);
      for (auto& l : o->phaser_lists) for (auto& e : l) scan(e.results, (const char*)&o->m[0x48]);
    }
    return 0;
  }
  std::printf("actors %zu, click areas %zu\n", r->room.actors.size(), host.areas.size());
  for (const auto& a : r->room.actors)
    std::printf("  actor object %06x frame %d depth %d at %d,%d flags %02x anim %d shown %dx%d %s\n", unsigned(a.object), host.object_find_loaded(a.object) ? int(std::int16_t(host.object_find_loaded(a.object)->m[0xc] | host.object_find_loaded(a.object)->m[0xd] << 8)) : -99, a.depth, a.obj_x, a.obj_y, a.s[0x38], int(a.s[0x8c]), int(a.s[0x54] | a.s[0x55] << 8), int(a.s[0x56] | a.s[0x57] << 8), host.object_name(a.object).c_str());
  for (const auto& c : host.areas)
    std::printf("  area object %06x (%d,%d)-(%d,%d) depth %d %s %s\n", unsigned(c.object), c.left, c.top, c.right, c.bottom, c.depth,
                c.enabled ? "on" : "off", host.object_name(c.object).c_str());
  std::vector<std::int32_t> ids;
  for (const auto& a : r->room.actors) if (a.object >= 0 && !a.crew) ids.push_back(a.object);
  for (auto* o : host.list_objects(0x90)) {
    std::int32_t id; std::memcpy(&id, &o->m[0], 4);
    if (!(o->m[4] & 0x40) && std::find(ids.begin(), ids.end(), id) == ids.end()) ids.push_back(id);
  }
  if (const char* only = std::getenv("AFU_ONLY")) { ids.clear(); ids.push_back(std::int32_t(std::strtol(only, nullptr, 16))); }
  const char* names[] = {"walk", "look", "use", "talk"};
  const std::uint8_t events[] = {script::kLook, script::kUse, script::kTalk};
  if (std::getenv("AFU_NOCLICK")) ids.clear();
  for (std::int32_t id : ids) {
    if (auto* o = host.object_find(id)) {
      std::printf("object %06x flags %02x kind %d width %d lists:", unsigned(id), o->m[4], o->m[0xc9], int(std::int16_t(o->m[0x3e] | o->m[0x3f] << 8)));
      for (auto& l : o->lists) { std::printf(" ["); for (auto& e : l) { std::printf("%s", e.condition ? "c:" : ""); for (auto& r : e.results) std::printf("%x ", r.type); std::printf("|"); } std::printf("]"); }
      std::printf("\n");
    }
    for (int e = 0; e < 3; ++e) {
      host.runner.said.clear();
      const auto res = host.click_event(events[e], id, who, -1, -1);
      std::printf("%s %06x %s -> %x\n", names[e + 1], unsigned(id), host.object_name(id).c_str(), res);
      for (const auto& u : host.unhandled) std::printf("    ! %s\n", u.c_str());
      host.unhandled.clear();
      for (const auto& s : host.runner.said) std::printf("    [%s] %s  {%s}\n", host.object_name(s.speaker).c_str(), s.text.c_str(), s.voice_file.c_str());
      if (host.runner.said.empty() && (res & 4)) {
        for (int t = 0; t < 3000 && host.runner.said.empty(); ++t) { r->room.clock += 4; away::update(r->room, *r->bank); host.tick(); host.runner.frame(); }
        for (const auto& s : host.runner.said) std::printf("    (after walk) [%s] %s\n", host.object_name(s.speaker).c_str(), s.text.c_str());
        for (const auto& a : r->room.actors) if (a.object == who) std::printf("    %s now at %d,%d%s\n", host.object_name(who).c_str(), a.obj_x, a.obj_y, a.path ? " (walking)" : "");
        for (const auto& u : host.unhandled) std::printf("    ! %s\n", u.c_str());
        host.unhandled.clear();
      }
    }
  }
  if (const char* wk = std::getenv("AFU_WALKTO")) {  // walk the current character there and run 20 s
    int x = 0, y = 0;
    std::sscanf(wk, "%d,%d", &x, &y);
    std::printf("squares:");
    for (auto* o : host.list_objects(0x88)) { std::int32_t rg; std::memcpy(&rg, &o->m[0xc4], 4); std::printf(" %s(region %d)", (const char*)&o->m[0x48], rg); }
    std::printf("\n");
    const std::int32_t on = std::getenv("AFU_WALKON") ? std::int32_t(std::strtol(std::getenv("AFU_WALKON"), nullptr, 16)) : -1;
    std::printf("walk -> %x\n", host.click_event(script::kWalk, on, host.leader_id(), x, y));
  }
  // let the screen run 20 seconds (timers)
  host.runner.said.clear();
  for (int t = 0; t < 73 * 20; ++t) { r->room.clock += 4; away::update(r->room, *r->bank); host.tick(); host.runner.frame(); }
  std::printf("after 20 s:\n");
  for (const auto& s : host.runner.said) std::printf("    [%s] %s\n", host.object_name(s.speaker).c_str(), s.text.c_str());
  for (const auto& u : host.unhandled) std::printf("    ! %s\n", u.c_str());
  std::printf("  screen now %d, communicator %s, keys %s\n", host.current_screen(), host.comm_enabled ? "on" : "off", host.keys_blocked ? "blocked" : "free");
  for (const auto& a : r->room.actors) std::printf("  actor %06x %s flags %02x at %d,%d\n", unsigned(a.object), host.object_name(a.object).c_str(), a.s[0x38], a.obj_x, a.obj_y);
  for (const auto& u : host.unhandled) std::printf("    ! %s\n", u.c_str());
  host.unhandled.clear();
  for (auto& a : r->room.actors) {
    std::int32_t fr, mk, sc; std::memcpy(&fr, &a.s[0x58], 4); std::memcpy(&mk, &a.s[0x84], 4); std::memcpy(&sc, &a.s[0x98], 4);
    sprite::Canvas cv;
    const bool ok = sprite::draw_sprite(cv, a.s, *r->bank);
    std::printf("  state %s flags %02x win2 %02x frame %x mark %x scale %d drawn %d\n", host.object_name(a.object).c_str(), a.s[0x38], a.s[0x15], unsigned(fr), unsigned(mk), sc, ok);
  }
  {  // how many pixels each actor changes when drawn
    sprite::Canvas base, with;
    std::vector<std::uint8_t> keep;
    for (auto& a : r->room.actors) keep.push_back(a.s[0x38]);
    for (auto& a : r->room.actors) a.s[0x38] &= std::uint8_t(~1);
    away::draw(r->room, *r->bank, base);
    for (std::size_t i = 0; i < r->room.actors.size(); ++i) {
      r->room.actors[i].s[0x38] = keep[i] | 1;
      away::draw(r->room, *r->bank, with);
      int n = 0;
      for (std::size_t k = 0; k < base.pixels.size(); ++k) n += base.pixels[k] != with.pixels[k];
      std::printf("  actor %zu %s draws %d pixels\n", i, host.object_name(r->room.actors[i].object).c_str(), n);
      r->room.actors[i].s[0x38] &= std::uint8_t(~1);
    }
    for (std::size_t i = 0; i < r->room.actors.size(); ++i) r->room.actors[i].s[0x38] = keep[i];
  }
  if (const char* th = std::getenv("AFU_THEN")) {  // "event,id": one more event after the 20 s, then 20 s more
    int ev = 0; unsigned id = 0; int other = -1;
    std::sscanf(th, "%d,%x,%x", &ev, &id, &other);
    host.runner.said.clear();
    std::printf("then %d on %06x -> %x\n", ev, id, host.click_event(std::uint8_t(ev), std::int32_t(id), host.leader_id(), -1, -1, other));
    for (auto* o : host.list_objects(0x78)) if (o->phaser) std::printf("  phaser data: %06x %s health %d/%d stun %d state %d\n", unsigned(o->m[0] | o->m[1] << 8 | o->m[2] << 16), (const char*)&o->m[0x48], int(std::int8_t((*o->phaser)[7])), int(std::int8_t((*o->phaser)[6])), int(std::int8_t((*o->phaser)[9])), o->m[8]);
    for (int t = 0; t < 73 * 20; ++t) { r->room.clock += 4; away::update(r->room, *r->bank); host.tick(); host.runner.frame(); }
    for (const auto& s : host.runner.said) std::printf("    [%s] %s\n", host.object_name(s.speaker).c_str(), s.text.c_str());
    for (const auto& u : host.unhandled) std::printf("    ! %s\n", u.c_str());
    for (const auto& a : r->room.actors) if (a.crew) std::printf("  crew %s at %d,%d%s\n", host.object_name(a.object).c_str(), a.obj_x, a.obj_y, a.path ? " walking" : "");
  }
  for (const auto& t : host.trace) std::printf("T %s\n", t.c_str());
  std::printf("hit test:");
  for (int y = 0; y < 400; y += 40) { std::printf("\n "); for (int x = 0; x < 640; x += 20) { auto id = host.object_at(x, y); std::printf("%c", id < 0 ? '.' : id < 0x10 ? char('0' + id) : char('a' + (id & 0xf))); } }
  std::printf("\nnot connected yet:\n");
  for (const auto& u : host.unhandled) std::printf("  %s\n", u.c_str());
}
