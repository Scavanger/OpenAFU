// SPDX-License-Identifier: GPL-3.0-or-later
// The launcher: a screen in the style of a Starfleet computer panel, shown on every start. Not part of the
// original game. Its pages:
//  - GAME SOURCE: the player's copy of the game (a folder, CD drive or CD image); OpenAFU checks it at
//    once and says what it found. With a working copy remembered it opens ready: ENGAGE (or Enter) plays.
//  - ENHANCEMENTS: classic or enhanced drawing (docs/agent-notes/3d-rendering-plan.md), and later one
//    switch per technique as each is built.
#pragma once

#include <SDL3/SDL.h>

#include <filesystem>
#include <memory>
#include <string>

#include "afu/dos/game_files.h"
#include "display.h"

namespace afu::platform {

struct LauncherChoice {
  std::shared_ptr<afu::dos::GameFiles> game;  // in: the copy remembered (null if none works); out: the one to play
  std::filesystem::path picked;               // what to remember in openafu.ini (game=)
  GraphicsSettings graphics;                  // in and out
};

// Shows the launcher in `window` until the player presses ENGAGE with a copy that works (true) or closes it
// (false). `problem`: shown at the start, e.g. why the copy used before no longer works. `gl_problem` is
// empty when enhanced drawing is possible on this computer. The renderer's logical size is changed while
// it runs and put back to 640 x 480 afterwards.
bool run_launcher(SDL_Window* window, SDL_Renderer* renderer, const std::string& problem, const std::string& gl_problem,
                  LauncherChoice& io);

}  // namespace afu::platform
