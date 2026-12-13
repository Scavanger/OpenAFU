// SPDX-License-Identifier: GPL-3.0-or-later
// Checks the game's files as the game finds them in a picked game copy (folder, CD drive or CD image)
// against reference folders holding the same files unpacked: every reference file must come out the same.
//   afu-game-source-check <picked> <reference folder>...
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "afu/dos/game_files.h"

namespace fs = std::filesystem;

int main(int argc, char** argv) {
  if (argc < 3) { std::fprintf(stderr, "usage: %s <picked> <reference folder>...\n", argv[0]); return 2; }
  std::string report;
  auto game = afu::dos::GameFiles::detect(fs::u8path(argv[1]), report);
  std::printf("detect: %s\n", report.c_str());
  if (!game) return 1;
  int checked = 0, missing = 0, different = 0;
  for (int a = 2; a < argc; ++a)
    for (const auto& e : fs::directory_iterator(fs::u8path(argv[a]))) {
      if (!e.is_regular_file()) continue;
      std::ifstream in(e.path(), std::ios::binary);
      const std::vector<std::uint8_t> want((std::istreambuf_iterator<char>(in)), {});
      const auto got = game->resource(e.path().filename().string());
      ++checked;
      if (!got) { if (++missing <= 10) std::printf("missing %s\n", e.path().filename().string().c_str()); }
      else if (*got != want) { if (++different <= 10) std::printf("different %s\n", e.path().filename().string().c_str()); }
    }
  std::printf("%d files checked, %d missing, %d different\n", checked, missing, different);
  return missing || different ? 1 : 0;
}
