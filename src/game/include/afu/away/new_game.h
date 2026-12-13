// SPDX-License-Identifier: GPL-3.0-or-later
// The state of a new game, as the original writes it on its first run: main/sttng.cpp's start-up (0x13c99)
// sets up the world, the Enterprise, astrogation and the computer from the game's files, the films are
// marked seen (0x13c2e), and the ship loop (main/shiploop.cpp 0x1319a) finds no savegame.0 and writes it
// (SaveGame(-1)). Every new game starts from that file (the pause menu's NEW loads it).
#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace afu::away {

// The bytes of savegame.0 for this copy of the game (its files found through find_game_file). `clock`:
// the game clock to save it at; `difficulty`: the setting when it is made (0x18955c: 0 easy, 1, 2 hard), which
// decides whether Geordi runs engineering and whether the weapons fire by themselves. Empty, with the reason
// in *error, when a file it needs is missing.
std::vector<std::uint8_t> build_new_game(const std::vector<std::filesystem::path>& folders, std::int32_t clock, int difficulty,
                                         std::string* error = nullptr);

}  // namespace afu::away
