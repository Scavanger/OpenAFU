// SPDX-License-Identifier: GPL-3.0-or-later
// Builds savegame.0 for a game copy and compares it, block by block, with one the original wrote.
//   afu-new-game-check <game copy> <the original's savegame.0> [out file]
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "afu/away/load.h"
#include "afu/away/new_game.h"
#include "afu/away/savegame.h"
#include "afu/dos/game_files.h"

namespace fs = std::filesystem;

int main(int argc, char** argv) {
  if (argc < 3) { std::fprintf(stderr, "usage: %s <game copy> <savegame.0> [out]\n", argv[0]); return 2; }
  std::string report;
  auto game = afu::dos::GameFiles::detect(fs::u8path(argv[1]), report);
  if (!game) { std::printf("game: %s\n", report.c_str()); return 1; }
  afu::away::set_game_file_source([game](const std::string& n) { return game->resource(n); });
  std::ifstream in(fs::u8path(argv[2]), std::ios::binary);
  const std::vector<std::uint8_t> ref((std::istreambuf_iterator<char>(in)), {});
  const auto rs = afu::away::parse_savegame(ref);
  if (!rs) { std::printf("cannot read the reference\n"); return 1; }
  std::string why;
  const auto built = afu::away::build_new_game({}, rs->clock, argc > 4 ? std::atoi(argv[4]) : 0, &why);
  if (built.empty()) { std::printf("build failed: %s\n", why.c_str()); return 1; }
  if (argc > 3) { std::ofstream o(fs::u8path(argv[3]), std::ios::binary); o.write(reinterpret_cast<const char*>(built.data()), std::streamsize(built.size())); }
  const auto bs = afu::away::parse_savegame(built);
  if (!bs) { std::printf("cannot read the built file\n"); return 1; }
  static const char* names[] = {"computer", "astro", "movie", "regions", "conversations", "sensors", "world", "space", "loader"};
  int bad = 0;
  for (int k = 0; k < 9; ++k) {
    const auto& a = rs->blocks[std::size_t(k)];
    const auto& b = bs->blocks[std::size_t(k)];
    std::vector<std::size_t> diff;
    for (std::size_t i = 0; i < std::max(a.size(), b.size()); ++i)
      if (i >= a.size() || i >= b.size() || a[i] != b[i]) diff.push_back(i);
    std::printf("%-14s ref %5zu built %5zu  %s", names[k], a.size(), b.size(), diff.empty() ? "same" : "DIFFERENT at");
    for (std::size_t j = 0; j < diff.size() && j < 24; ++j) std::printf(" %zx", diff[j]);
    if (diff.size() > 24) std::printf(" ... (%zu bytes)", diff.size());
    std::printf("\n");
    if (!diff.empty()) ++bad;
  }
  return bad ? 1 : 0;
}
