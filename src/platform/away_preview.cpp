// SPDX-License-Identifier: GPL-3.0-or-later
// openafu-away: the away-team screen running in the native engine (no original program code), as it
// is being built. Click in the picture: the selected crew member walks there (walk button selected).
// The panel's action buttons select look, use, talk, walk. 1-4 select Riker, Data, Troi, La Forge.
// F11: borderless full screen. Esc: quit.
//
// Game files: the "data=" folders of openafu.ini next to this program, or the folders given on the
// command line. Screen: "away=<world>,<screen>" in openafu.ini (default 5,9: the Gatekeeper).
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

#include "afu/away/load.h"
#include "afu/away/panel.h"

namespace fs = std::filesystem;

int main(int argc, char** argv) {
  std::vector<fs::path> folders;
  int world = 5, screen = 9;
  const char* base_c = SDL_GetBasePath();
  const fs::path base = base_c ? fs::path(base_c) : fs::current_path();
  if (std::ifstream ini(base / "openafu.ini"); ini) {
    for (std::string line; std::getline(ini, line);) {
      if (!line.empty() && line.back() == '\r') line.pop_back();
      if (line.rfind("data=", 0) == 0) folders.emplace_back(fs::u8path(line.substr(5)));
      if (line.rfind("away=", 0) == 0) std::sscanf(line.c_str() + 5, "%d,%d", &world, &screen);
    }
  }
  for (int i = 1; i < argc; ++i) folders.emplace_back(fs::u8path(argv[i]));

  using namespace afu::away;
  auto loaded = load_room(folders, world, screen,
                          {{kRiker, 203, 265}, {kData, 553, 109}, {kTroi, 569, 109}, {kLaForge, 583, 107}});
  if (!SDL_Init(SDL_INIT_VIDEO)) return 1;
  if (!loaded) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenAFU away screen",
                             "Could not find the game files. Put this program next to openafu.ini (with data= lines).", nullptr);
    return 1;
  }
  LoadedRoom& r = *loaded;
  std::optional<Panel> panel = load_panel(r);
  if (panel) {
    set_portrait(*panel, r, kRiker);
    add_item(*panel, r, "TRICRDR.SPR");
    add_item(*panel, r, "PHASER2.SPR");
    add_item(*panel, r, "MEDKIT.SPR");
  }

  SDL_Window* window = SDL_CreateWindow("OpenAFU - native away-team screen (Riker)", 1280, 960, SDL_WINDOW_RESIZABLE);
  SDL_Renderer* renderer = SDL_CreateRenderer(window, nullptr);
  SDL_SetRenderLogicalPresentation(renderer, 640, 480, SDL_LOGICAL_PRESENTATION_LETTERBOX);
  SDL_Texture* texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, 640, 480);
  SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);

  const int crew_ids[4] = {kRiker, kData, kTroi, kLaForge};
  const char* crew_names[4] = {"Riker", "Data", "Troi", "La Forge"};
  int selected = 0;
  afu::sprite::Canvas canvas;
  std::vector<std::uint32_t> rgb(640 * 480);
  const Uint64 start = SDL_GetTicks();
  long ticks_done = 0;
  bool running = true;
  // for automatic checks: AFU_CLICK="ms,x,y" clicks there after ms; AFU_SHOT="ms,file.bmp" saves the picture and quits
  int click_ms = -1, click_x = 0, click_y = 0, shot_ms = -1;
  char shot_file[256] = {};
  if (const char* c = SDL_getenv("AFU_CLICK")) std::sscanf(c, "%d,%d,%d", &click_ms, &click_x, &click_y);
  if (const char* c = SDL_getenv("AFU_SHOT")) std::sscanf(c, "%d,%255s", &shot_ms, shot_file);
  while (running) {
    const int now_ms = int(SDL_GetTicks() - start);
    if (click_ms >= 0 && now_ms >= click_ms) {
      for (Actor& a : r.room.actors)
        if (a.object == crew_ids[selected]) walk_to(r.room, *r.bank, a, crew_ids[selected], click_x - 1, click_y - 1);
      click_ms = -1;
    }
    if (shot_ms >= 0 && now_ms >= shot_ms) {
      SDL_Surface* surf = SDL_CreateSurfaceFrom(640, 480, SDL_PIXELFORMAT_XRGB8888, rgb.data(), 640 * 4);
      SDL_SaveBMP(surf, shot_file);
      SDL_DestroySurface(surf);
      running = false;
    }
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      switch (e.type) {
        case SDL_EVENT_QUIT: running = false; break;
        case SDL_EVENT_KEY_DOWN:
          if (e.key.key == SDLK_ESCAPE) running = false;
          if (e.key.key == SDLK_F11) SDL_SetWindowFullscreen(window, !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN));
          if (e.key.key >= SDLK_1 && e.key.key <= SDLK_4) {
            selected = int(e.key.key - SDLK_1);
            if (panel) set_portrait(*panel, r, crew_ids[selected]);
            std::string t = std::string("OpenAFU - native away-team screen (") + crew_names[selected] + ")";
            SDL_SetWindowTitle(window, t.c_str());
          }
          break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
          if (e.button.button == SDL_BUTTON_LEFT) {
            float x = e.button.x, y = e.button.y;
            SDL_RenderCoordinatesFromWindow(renderer, e.button.x, e.button.y, &x, &y);
            if (y >= 400) {
              if (panel) click(*panel, int(x), int(y));
            } else if (x >= 0 && x < 640 && y >= 0 && (!panel || panel->mode == Mode::Walk))
              for (Actor& a : r.room.actors)
                if (a.object == crew_ids[selected])
                  walk_to(r.room, *r.bank, a, crew_ids[selected], int(x) - 1, int(y) - 1);  // the cursor's hot spot
          }
          break;
        default: break;
      }
    }
    // the game's timer: 72.8 ticks per second, the clock goes up 4 per tick
    const long due = long(double(SDL_GetTicks() - start) * 72.8 / 1000.0);
    for (int n = 0; ticks_done < due && n < 20; ++n, ++ticks_done) {
      r.room.clock += 4;
      update(r.room, *r.bank);
      if (panel) update(*panel, r);
    }
    if (ticks_done < due) ticks_done = due;  // never fall behind more than 20 ticks
    draw(r.room, *r.bank, canvas);
    if (panel) draw(*panel, r, canvas);
    for (std::size_t i = 0; i < rgb.size(); ++i) {
      const afu::Rgb& c = r.palette[canvas.pixels[i]];
      rgb[i] = std::uint32_t(c.r) << 16 | std::uint32_t(c.g) << 8 | c.b;
    }
    SDL_UpdateTexture(texture, nullptr, rgb.data(), 640 * 4);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    SDL_RenderTexture(renderer, texture, nullptr, nullptr);
    SDL_RenderPresent(renderer);
    SDL_Delay(5);
  }
  SDL_DestroyTexture(texture);
  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}
