// SPDX-License-Identifier: GPL-3.0-or-later
// Space combat (room 7) in openafu-away: the native combat (afu/space) on an arena made for the
// battle, its frames shown in the window, the mouse and keys fed to it, its script calls answered by
// the away engine's ScriptHost. Runs until combat leaves the room.
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "afu/away/script_host.h"
#include "afu/space/arena.h"

struct CombatScreenIo {
  SDL_Window* window = nullptr;
  SDL_Renderer* renderer = nullptr;
  SDL_Texture* texture = nullptr;
  std::vector<std::filesystem::path> folders;  // the game's files
  std::filesystem::path save_root;             // the folder holding "savegame" (options.dat)
  afu::away::ScriptHost* host = nullptr;
  std::function<void(const std::string&)> log;  // what happened (the log file)
  std::function<std::uint64_t()> ticks;          // milliseconds (the engine's timer)
  int* eng_difficulty = nullptr;                 // 0x161360: the difficulty engineering last set its delegate from
};

// The room combat left to: 0 the bridge, 9 engineering, ... (the original's room numbers); -1 when the
// window was closed during the battle. Throws std::runtime_error when combat cannot start (no program).
int run_combat(CombatScreenIo& io, afu::space::CombatState& state, const std::vector<std::uint8_t>& program);
