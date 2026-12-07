// SPDX-License-Identifier: GPL-3.0-or-later
// Runs the native combat (room 7) on its own: the arena from an emulator snapshot taken at the
// room's entry (afu-dos-run with AFU_SNAP_AT=80e90), the platform layer from space::CombatHost.
//   afu-combat-host arena.bin out-prefix data-folder...
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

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
  std::optional<std::vector<std::uint8_t>> load(const std::string& name) {
    std::string base = name;
    if (auto k = base.find_last_of("\\/"); k != std::string::npos) base = base.substr(k + 1);
    auto it = files.find(lower(base));
    if (it == files.end()) {
      std::fprintf(stderr, "no file %s\n", name.c_str());
      return std::nullopt;
    }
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
  void present(const std::uint8_t* px, const std::uint8_t* pal) override {
    const std::string name = out + "." + std::to_string(frames++) + ".ppm";
    if (std::FILE* f = std::fopen(name.c_str(), "wb")) {
      std::fprintf(f, "P6\n640 480\n255\n");
      for (int i = 0; i < 640 * 480; ++i)
        for (int k = 0; k < 3; ++k) std::fputc(std::min(255, pal[px[i] * 3 + k] * 4 + pal[px[i] * 3 + k] / 16), f);
      std::fclose(f);
    }
  }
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
  space::ArenaMem m;
  m.shift = 0x7ff0000;
  std::uint32_t esp = 0, clock = 0;
  {
    std::FILE* f = std::fopen(argv[1], "rb");
    if (!f) return 1;
    char magic[8];
    if (std::fread(magic, 1, 8, f) != 8 || std::fread(&esp, 4, 1, f) != 1 || std::fread(&clock, 4, 1, f) != 1) return 1;
    std::uint32_t a;
    std::vector<std::uint8_t> page(4096);
    while (std::fread(&a, 4, 1, f) == 1 && std::fread(page.data(), 1, 4096, f) == 4096) {
      m.map(a, 4096);
      m.write(a, page.data(), 4096);
    }
    std::fclose(f);
  }
  space::CombatHost host(m, sv);
  std::map<std::uint32_t, int> missing;
  host.on_missing = [&](std::uint32_t a, const std::vector<std::uint32_t>& args) {
    if (missing[a]++ < 3) {
      std::fprintf(stderr, "missing %x(", a);
      for (auto x : args) std::fprintf(stderr, " %x", x);
      std::fprintf(stderr, " )\n");
    }
  };
  int rc = 0;
  try {
    const std::uint32_t room = space::combat_room(m, host, esp);
    std::fprintf(stderr, "room 7 -> %u\n", room);
  } catch (space::ArenaFault& e) {
    std::fprintf(stderr, "arena fault at %08x (%s)\n", e.address, e.write ? "write" : "read");
    rc = 1;
  } catch (std::exception& e) {
    std::fprintf(stderr, "stopped: %s\n", e.what());
    rc = 1;
  }
  for (auto& [a, n] : missing) std::fprintf(stderr, "missing %x x%d\n", a, n);
  return rc;
}
