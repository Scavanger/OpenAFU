// SPDX-License-Identifier: GPL-3.0-or-later
// Choosing the player's copy of the game: a screen in the style of a Starfleet computer panel, shown on
// the first start (and when Shift is held while OpenAFU starts). The player picks a folder, a CD drive
// or a CD image; OpenAFU checks it at once and says what it found. Not part of the original game.
#pragma once

#include <SDL3/SDL.h>

#include <filesystem>
#include <memory>
#include <string>

#include "afu/dos/game_files.h"

namespace afu::platform {

struct GameChoice {
  std::shared_ptr<afu::dos::GameFiles> game;
  std::filesystem::path picked;  // what to remember in openafu.ini (game=)
};

// Is Shift held down right now (also before OpenAFU's window exists)?
bool shift_held();

// Shows the chooser in `window` until the player has picked a copy that works and pressed ENGAGE (true),
// or closed it (false). `problem`: shown at the start, e.g. why the copy used before no longer works.
// The renderer's logical size is changed while it runs and put back to 640 x 480 afterwards.
bool pick_game(SDL_Window* window, SDL_Renderer* renderer, const std::string& problem, GameChoice& out);

}  // namespace afu::platform
