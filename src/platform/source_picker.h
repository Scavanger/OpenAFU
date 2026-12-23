// SPDX-License-Identifier: GPL-3.0-or-later
// The launcher: a screen in the style of a Starfleet computer panel, shown on every start. Not part of the
// original game. Its pages:
//  - GAME SOURCE: the player's copy of the game (a folder, CD drive or CD image); OpenAFU checks it at
//    once and says what it found. With a working copy remembered it opens ready: ENGAGE (or Enter) plays.
//  - Display, space combat, star maps, planets and gameplay share their settings with combat's F1 menu.
//  - LOAD GAME (a button beside ENGAGE): the player's saved games, newest first; picking one starts the
//    game straight from that save, as the pause menu's Load does.
// The GAME SOURCE page also carries the update check (update_check.h) and INSTALL LANGUAGE PACK
// (afu/language_install.h): a finished pack, or one made here from a translated release of the game. DISPLAY has
// INSTALL VIDEO PACK (afu/enhance/video_pack.h), which copies packs of new film pictures.
#pragma once

#include <SDL3/SDL.h>

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "afu/dos/game_files.h"
#include "afu/enhance/video_pack.h"
#include "display.h"

namespace afu::platform {

// A saved game the launcher offers (listed by the game, which reads the save folder).
struct SavedGame {
  int number = 0;     // the slot: 1..9 the original's, above 9 OpenAFU's extra slots
  std::string name;   // as typed in the pause menu
  std::string when;   // when it was saved, e.g. "19 DEC 2026   18:20"
  long long stamp = 0;  // (for the order: newest first)
};

struct LauncherChoice {
  std::shared_ptr<afu::dos::GameFiles> game;  // in: the copy remembered (null if none works); out: the one to play
  std::filesystem::path picked;               // what to remember in openafu.ini (game=)
  GraphicsSettings graphics;                  // in and out
  std::vector<SavedGame> saves;               // in: the saves that can be loaded
  std::vector<std::string> text_packs{"original"}, voice_packs{"original"};
  std::string language, voices;
  std::filesystem::path languages_dir;        // in: where INSTALL LANGUAGE PACK puts a pack
  std::vector<afu::enhance::VideoPack> videos;  // in: the video packs there are; out: with those installed here
  std::filesystem::path videos_dir;           // in: where INSTALL VIDEO PACK puts them
  int load = -1;                              // out: the slot to start from (-1: start as usual)
};

// Shows the launcher in `window` until the player presses ENGAGE with a copy that works (true) or closes it
// (false). `problem`: shown at the start, e.g. why the copy used before no longer works. `gl_problem` is
// empty when enhanced drawing is possible on this computer. The renderer's logical size is changed while
// it runs and put back to 640 x 480 afterwards.
bool run_launcher(SDL_Window* window, SDL_Renderer* renderer, const std::string& problem, const std::string& gl_problem,
                  LauncherChoice& io);

}  // namespace afu::platform
