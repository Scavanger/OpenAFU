// SPDX-License-Identifier: GPL-3.0-or-later
// Runs the native combat (room 7) on its own: the arena from an emulator snapshot taken at the
// room's entry (afu-dos-run with AFU_SNAP_AT=80e90), the platform layer from space::CombatHost.
//   afu-combat-host arena.bin out-prefix data-folder...
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <cstdlib>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "afu/space/arena.h"
#include "afu/space/host.h"
#include "afu/space/setup.h"

namespace fs = std::filesystem;
using namespace afu;

namespace {

std::string lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

struct Services final : space::CombatServices {
  std::map<std::string, fs::path> files;  // lower-case base name → path
  std::string out;
  int frames = 0;
  std::uint32_t milliseconds() override { return std::uint32_t(frames) * 33; }
  int every = 30;  // write every n-th frame
  space::Mem* mem = nullptr;
  int leave_at = 900;
  std::optional<std::vector<std::uint8_t>> load(const std::string& name) {
    std::string base = name;
    if (auto k = base.find_last_of("\\/"); k != std::string::npos) base = base.substr(k + 1);
    auto it = files.find(lower(base));
    if (it == files.end()) {
      std::fprintf(stderr, "no file %s\n", name.c_str());
      return std::nullopt;
    }
    if (std::getenv("AFU_FILES")) std::fprintf(stderr, "file %s\n", it->second.string().c_str());
    std::FILE* f = std::fopen(it->second.string().c_str(), "rb");
    if (!f) return std::nullopt;
    std::vector<std::uint8_t> v;
    std::fseek(f, 0, SEEK_END);
    v.resize(std::size_t(std::ftell(f)));
    std::fseek(f, 0, SEEK_SET);
    if (!v.empty() && std::fread(v.data(), 1, v.size(), f) != v.size()) v.clear();
    std::fclose(f);
    return v;
  }
  std::optional<std::vector<std::uint8_t>> game_file(const std::string& name) override { return load(name); }
  std::optional<std::vector<std::uint8_t>> save_file(const std::string& name) override { return load(name); }
  // AFU_FNPTRS=starts.txt: at frame 5 (the battle set up), every word in the program's data and the
  // heap that holds one of these code addresses (hex, one a line), as "where value"
  void scan_pointers() {
    std::FILE* f = std::fopen(std::getenv("AFU_FNPTRS"), "r");
    if (!f) return;
    std::set<std::uint32_t> starts;
    for (unsigned a; std::fscanf(f, "%x", &a) == 1;) starts.insert(a + 0x7ff0000);
    std::fclose(f);
    auto* am = static_cast<space::ArenaMem*>(mem);
    auto scan = [&](std::uint32_t from, std::uint32_t to) {
      for (std::uint32_t a = from; a + 4 <= to; a += 4) {
        if (!am->mapped(a)) { a = (a | 0xfff) - 3; continue; }
        const std::uint32_t v = am->r32(a);
        if (starts.count(v)) std::printf("fnptr %08x %x\n", a, v - 0x7ff0000);
      }
    };
    scan(0x7ff0000 + 0xe0000, 0x7ff0000 + 0x2621b0);
    scan(0x30000000, 0x34000000);
  }
  // AFU_CALL="frame:hexaddr": that routine called with the player's ship at that frame (tests)
  space::Fallback* host = nullptr;
  int call_at = -1;
  std::uint32_t call_addr = 0;
  void present(const std::uint8_t* px, const std::uint8_t* pal) override {
    if (frames == call_at && host) {
      call_at = -1;
      host->call(call_addr, {mem->r32(mem->r32(mem->g(0x211380)) + 0xc)});
    }
    if (frames == 5 && std::getenv("AFU_FNPTRS")) scan_pointers();
    if (frames == 50 && std::getenv("AFU_DUMPPICS")) {  // tests: the delegate pictures P+0xc +0x38 / +0x3c
      const std::uint32_t pics = mem->r32(mem->r32(mem->g(0x1896a4)) + 0xc);
      for (std::uint32_t o : {0x38u, 0x3cu}) {
        const std::uint32_t p = mem->r32(pics + o);
        const unsigned w = mem->r16(p), h = mem->r16(p + 2);
        std::fprintf(stderr, "pic +%x at %x: %ux%u\n", o, p, w, h);
        if (FILE* f = std::fopen((out + ".pic" + std::to_string(o) + ".ppm").c_str(), "wb")) {
          std::fprintf(f, "P6\n%u %u\n255\n", w, h);
          for (unsigned i = 0; i < w * h; ++i) {
            const int c = mem->r8(p + 4 + i);
            for (int k = 0; k < 3; ++k) std::fputc(std::min(255, pal[c * 3 + k] * 4), f);
          }
          std::fclose(f);
        }
      }
    }
    if (std::getenv("AFU_P75")) {  // tests: P +0x75 (Worf's delegate) as it changes
      static int last = -1;
      const std::uint32_t PP = mem->r32(mem->g(0x1896a4));
      const std::uint32_t sl = mem->r32(PP + 0x90);
      const int v = mem->r8(PP + 0x75) | (sl && mem->r32(sl + 0x60) == mem->r32(mem->r32(PP + 0xc) + 0x38) ? 2 : 0);
      if (v != last) std::fprintf(stderr, "frame %d: P+0x75 = %d\n", frames, v);
      last = v;
    }
    if (frames > 4000) throw std::runtime_error("too many frames");
    if (frames++ % every != 0) return;
    const std::string name = out + "." + std::to_string(frames - 1) + ".ppm";
    if (std::FILE* f = std::fopen(name.c_str(), "wb")) {
      std::fprintf(f, "P6\n640 480\n255\n");
      for (int i = 0; i < 640 * 480; ++i)
        for (int k = 0; k < 3; ++k) std::fputc(std::min(255, pal[px[i] * 3 + k] * 4 + pal[px[i] * 3 + k] / 16), f);
      std::fclose(f);
    }
  }
  std::map<std::int32_t, std::unique_ptr<script::Object>> objects;
  static std::vector<script::Entry> entries(const std::vector<ResultBlock>& blocks) {
    std::vector<script::Entry> out;
    for (std::size_t k = 0; k < blocks.size(); ++k) {
      script::Entry e;
      e.condition = blocks[k].condition;
      e.results = blocks[k].results;
      e.order = std::int32_t(k);
      out.push_back(std::move(e));
    }
    return out;
  }
  script::Object* object(std::int32_t id) override {
    if (auto it = objects.find(id); it != objects.end()) return it->second.get();
    char name[32];
    std::snprintf(name, sizeof name, "o_%06x.bst", unsigned(id));
    auto f = load(name);
    if (!f) return nullptr;
    auto file = parse_object_file(*f);
    if (!file) return nullptr;
    auto o = std::make_unique<script::Object>();
    o->m = file->header;
    o->m.resize(0x108);
    for (int k = 0; k < 4; ++k) o->lists[std::size_t(k)] = entries(file->lists[std::size_t(k)]);
    std::snprintf(name, sizeof name, "p_%06x.bst", unsigned(id));
    if (auto pf = files.count(name) ? load(name) : std::nullopt)
      if (auto p = parse_phaser_file(*pf)) {
        o->phaser = p->image;
        o->phaser_lists[0] = entries(p->stun);
        o->phaser_lists[1] = entries(p->gtp);
        o->phaser_lists[2] = entries(p->kill);
      }
    script::Object* raw = o.get();
    objects[id] = std::move(o);
    return raw;
  }
  // Scripted clicks: AFU_CLICK="frame:x:y,..." (pressed at that frame, released the next).
  std::vector<std::array<int, 3>> clicks;
  space::MouseState mouse() override {
    space::MouseState ms;
    for (auto& c : clicks) {
      if (frames == c[0]) {
        ms.x = ms.down_x = c[1];
        ms.y = ms.down_y = c[2];
        ms.buttons = 1;
        ms.left_downs = 1;
      } else if (frames == c[0] + 1) {
        ms.x = c[1];
        ms.y = c[2];
        ms.left_ups = 1;
      }
    }
    return ms;
  }
  // Scripted keys: AFU_KEYS="frame:hexkey,..." ((scan << 8 | char) << 16 | shift)
  std::vector<std::pair<int, std::uint32_t>> keys;
  std::uint32_t key() override {
    for (auto& k : keys)
      if (k.first >= 0 && frames >= k.first) {
        k.first = -1;
        return k.second;
      }
    return 0;
  }
  std::uint8_t comm[9] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
  std::uint8_t* comm_globals() override { return comm; }
  std::vector<std::uint8_t> world_bytes;
  std::span<std::uint8_t> world() override { return world_bytes; }
  void mono(const std::string& t) override { std::fprintf(stderr, "mono: %s", t.c_str()); if (t.empty() || t.back() != '\n') std::fputc('\n', stderr); }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc < 4) {
    std::fprintf(stderr, "usage: %s arena.bin out-prefix data-folder...\n", argv[0]);
    return 2;
  }
  Services sv;
  sv.out = argv[2];
  for (int i = 3; i < argc; ++i)
    for (auto& e : fs::recursive_directory_iterator(argv[i]))
      if (e.is_regular_file()) sv.files.emplace(lower(e.path().filename().string()), e.path());
  space::ArenaMem snap;
  snap.shift = 0x7ff0000;
  std::uint32_t esp = 0, clock = 0;
  {
    std::FILE* f = std::fopen(argv[1], "rb");
    if (!f) return 1;
    char magic[8];
    if (std::fread(magic, 1, 8, f) != 8 || std::fread(&esp, 4, 1, f) != 1 || std::fread(&clock, 4, 1, f) != 1) return 1;
    std::uint32_t a;
    std::vector<std::uint8_t> page(4096);
    while (std::fread(&a, 4, 1, f) == 1 && std::fread(page.data(), 1, 4096, f) == 4096) {
      snap.map(a, 4096);
      snap.write(a, page.data(), 4096);
    }
    std::fclose(f);
  }
  if (const char* c = std::getenv("AFU_CLICK")) {
    std::string list = c;
    for (std::size_t p = 0; p < list.size();) {
      std::size_t q = list.find(',', p);
      if (q == std::string::npos) q = list.size();
      int f = 0, x = 0, y = 0;
      if (std::sscanf(list.substr(p, q - p).c_str(), "%d:%d:%d", &f, &x, &y) == 3) sv.clicks.push_back({f, x, y});
      p = q + 1;
    }
  }
  if (const char* e = std::getenv("AFU_EVERY")) sv.every = std::atoi(e);
  if (const char* c = std::getenv("AFU_KEYS")) {
    std::string list = c;
    for (std::size_t p = 0; p < list.size();) {
      std::size_t q = list.find(',', p);
      if (q == std::string::npos) q = list.size();
      int f = 0;
      unsigned k = 0;
      if (std::sscanf(list.substr(p, q - p).c_str(), "%d:%x", &f, &k) == 2) sv.keys.push_back({f, k});
      p = q + 1;
    }
  }
  // AFU_BUILD=STTNG.OVL: the arena made from nothing (space::build_arena), the game's state taken
  // from the snapshot (the Enterprise, the settings, the world record).
  space::ArenaMem fresh;
  const char* build = std::getenv("AFU_BUILD");
  space::ArenaMem& m = build ? fresh : snap;
  if (const char* w = std::getenv("AFU_WATCH")) m.watch = std::uint32_t(std::stoul(w, nullptr, 16));
  engineering::ShipSystems ship = engineering::new_ship(0);
  space::CombatState state;
  if (build) {
    state.ship = &ship;
    space::read_back(snap, state);
    state.difficulty = int(snap.r32(snap.g(0x18955c)));
    state.combat_difficulty = int(snap.r32(snap.g(0x16642c)));
    state.auto_weapons = snap.r8(snap.r32(snap.g(0x1896a4)) + 0x75) != 0;
    state.clock = clock ? clock : snap.r32(snap.g(0x159554));
    const std::uint32_t w = snap.r32(snap.g(0x2115b8));
    sv.world_bytes.resize(0xec);
    snap.read(w, sv.world_bytes.data(), 0xec);
    esp = space::kCombatEsp;
  }
  sv.mem = &m;
  space::CombatHost host(m, sv);
  sv.host = &host;
  if (const char* c = std::getenv("AFU_CALL")) std::sscanf(c, "%d:%x", &sv.call_at, &sv.call_addr);
  if (build) {
    std::FILE* f = std::fopen(build, "rb");
    if (!f) return 1;
    std::vector<std::uint8_t> program;
    for (int c; (c = std::fgetc(f)) != EOF;) program.push_back(std::uint8_t(c));
    std::fclose(f);
    space::build_arena(m, host, program, state);
  }
  m.trace = std::getenv("AFU_INPUTS") != nullptr;
  std::map<std::uint32_t, int> missing;
  host.on_missing = [&](std::uint32_t a, const std::vector<std::uint32_t>& args) {
    if (missing[a]++ < 3) {
      std::fprintf(stderr, "missing %x(", a);
      for (auto x : args) std::fprintf(stderr, " %x", x);
      std::fprintf(stderr, " )\n");
    }
  };
  std::vector<std::string> recent;
  host.on_call = [&](std::uint32_t a, const std::vector<std::uint32_t>& args) {
    char b[160];
    int n = std::snprintf(b, sizeof b, "f%d %x(", sv.frames, a);
    for (auto x : args) n += std::snprintf(b + n, sizeof b - std::size_t(n), " %x", x);
    std::snprintf(b + n, sizeof b - std::size_t(n), " )");
    recent.push_back(b);
    if (recent.size() > 30) recent.erase(recent.begin());
  };
  int rc = 0;
  try {
    const std::uint32_t room = space::combat_room(m, host, esp);
    std::fprintf(stderr, "room 7 -> %u\n", room);
  } catch (space::ArenaFault& e) {
    std::fprintf(stderr, "arena fault at %08x (%s)\n", e.address, e.write ? "write" : "read");
    rc = 1;
    for (auto& r : recent) std::fprintf(stderr, "  %s\n", r.c_str());
  } catch (std::exception& e) {
    std::fprintf(stderr, "stopped: %s\n", e.what());
    rc = 1;
  }
  if (m.trace)
    if (std::FILE* f = std::fopen(std::getenv("AFU_INPUTS"), "w")) {
      for (auto& [a, v] : m.inputs) std::fprintf(f, "%08x %02x\n", a, v);
      std::fclose(f);
    }
  for (auto& [a, n] : missing) std::fprintf(stderr, "missing %x x%d\n", a, n);
  return rc;
}
