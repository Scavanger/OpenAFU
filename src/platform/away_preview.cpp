// SPDX-License-Identifier: GPL-3.0-or-later
// openafu-away: the away-team screen running in the native engine (no original program code), as it
// is being built. The panel's action buttons select look, use, talk, walk; clicking in the picture
// then walks there, or looks at / uses / talks to what is under the cursor, running the game's own
// scripts (lines are shown in a box; click to go on; choices are picked by clicking one).
// 1-4 select Riker, Data, Troi, La Forge.
// F11: borderless full screen. Esc: quit.
//
// Game files: the "data=" folders of openafu.ini next to this program, or the folders given on the
// command line. Screen: "away=<world>,<screen>" in openafu.ini (default 5,9: the Gatekeeper).
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "afu/away/load.h"
#include "afu/away/panel.h"
#include "afu/away/script_host.h"
#include "afu/away/speech.h"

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
                          {{kRiker, 203, 265}, {kData, 553, 109}, {kTroi, 569, 109}, {kLaForge, 583, 107}}, {}, false);
  if (!SDL_Init(SDL_INIT_VIDEO)) return 1;
  if (!loaded) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenAFU away screen",
                             "Could not find the game files. Put this program next to openafu.ini (with data= lines).", nullptr);
    return 1;
  }
  LoadedRoom& r = *loaded;
  ScriptHost host(r, world, screen);
  host.setup_screen();
  std::optional<afu::Font> font;
  if (auto f = find_game_file(folders, "font0.fon")) font = afu::parse_font(*f);
  TextStyle style{nearest(r.palette, 255, 255, 160), nearest(r.palette, 0, 0, 40), nearest(r.palette, 120, 140, 255)};
  std::int32_t line_shown_at = -1;          // clock when the current line appeared
  std::vector<std::array<int, 4>> menu_boxes;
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
  // what a click in the picture does
  auto picture_click = [&](int x, int y) {
    if (host.runner.line()) { host.runner.answer(0); line_shown_at = -1; return; }
    if (host.runner.menu()) {
      for (std::size_t k = 0; k < menu_boxes.size(); ++k)
        if (x >= menu_boxes[k][0] && x < menu_boxes[k][2] && y >= menu_boxes[k][1] && y < menu_boxes[k][3]) host.runner.answer(int(k));
      return;
    }
    const int who = crew_ids[selected];
    const Mode mode = panel ? panel->mode : Mode::Walk;
    if (mode == Mode::Walk) { host.click(afu::script::kWalk, -1, who, x - 1, y - 1); return; }  // the cursor's hot spot
    const std::int32_t id = host.object_at(x, y);
    if (id < 0) return;
    const std::uint8_t ev = mode == Mode::Look ? afu::script::kLook : mode == Mode::Use ? afu::script::kUse : afu::script::kTalk;
    host.click(ev, id, who, x, y);
  };
  auto any_click = [&](int x, int y) {
    if (y >= 400) { if (panel && !host.runner.busy()) click(*panel, x, y); }
    else if (x >= 0 && x < 640 && y >= 0) picture_click(x, y);
  };
  int mouse_x = -1, mouse_y = -1;
  // for automatic checks: AFU_CLICK="ms,x,y;ms,x,y;..." clicks there after ms; AFU_SHOT="ms,file.bmp" saves the picture and quits
  struct Planned { int ms, x, y; };
  std::vector<Planned> planned;
  if (const char* c = SDL_getenv("AFU_CLICK"))
    for (const char* p = c; p && *p;) {
      Planned pl{};
      if (std::sscanf(p, "%d,%d,%d", &pl.ms, &pl.x, &pl.y) == 3) planned.push_back(pl);
      p = std::strchr(p, ';');
      if (p) ++p;
    }
  int shot_ms = -1;
  char shot_file[256] = {};
  if (const char* c = SDL_getenv("AFU_SHOT")) std::sscanf(c, "%d,%255s", &shot_ms, shot_file);
  while (running) {
    const int now_ms = int(SDL_GetTicks() - start);
    for (auto& pl : planned)
      if (pl.ms >= 0 && now_ms >= pl.ms) { any_click(pl.x, pl.y); pl.ms = -1; }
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
          if (e.key.key >= SDLK_1 && e.key.key <= SDLK_4 && !host.runner.busy()) {
            selected = int(e.key.key - SDLK_1);
            if (panel) set_portrait(*panel, r, crew_ids[selected]);
            host.select(crew_ids[selected]);
            std::string t = std::string("OpenAFU - native away-team screen (") + crew_names[selected] + ")";
            SDL_SetWindowTitle(window, t.c_str());
          }
          break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
          if (e.button.button == SDL_BUTTON_LEFT) {
            float x = e.button.x, y = e.button.y;
            SDL_RenderCoordinatesFromWindow(renderer, e.button.x, e.button.y, &x, &y);
            any_click(int(x), int(y));
          }
          break;
        case SDL_EVENT_MOUSE_MOTION: {
          float x = e.motion.x, y = e.motion.y;
          SDL_RenderCoordinatesFromWindow(renderer, e.motion.x, e.motion.y, &x, &y);
          mouse_x = int(x);
          mouse_y = int(y);
          break;
        }
        default: break;
      }
    }
    // the game's timer: 72.8 ticks per second, the clock goes up 4 per tick
    const long due = long(double(SDL_GetTicks() - start) * 72.8 / 1000.0);
    for (int n = 0; ticks_done < due && n < 20; ++n, ++ticks_done) {
      r.room.clock += 4;
      update(r.room, *r.bank);
      host.tick();
      if (panel) update(*panel, r);
    }
    if (ticks_done < due) ticks_done = due;  // never fall behind more than 20 ticks
    host.runner.frame();                       // the script goes on until it waits again
    if (const Speech* line = host.runner.line()) {
      if (line_shown_at < 0) line_shown_at = r.room.clock;
      if (r.room.clock - line_shown_at >= speech_time(line->text)) { host.runner.answer(0); line_shown_at = -1; }
    }
    draw(r.room, *r.bank, canvas);
    if (panel) draw(*panel, r, canvas);
    menu_boxes.clear();
    if (font) {
      if (const Speech* line = host.runner.line()) {
        int x = 320, bottom = 60;
        for (const Actor& a : r.room.actors)
          if (a.object == line->speaker && a.object >= 0) {
            std::int16_t ax, ay, ah;
            std::memcpy(&ax, &a.s[afu::sprite::spr::kX], 2);
            std::memcpy(&ay, &a.s[afu::sprite::spr::kY], 2);
            std::memcpy(&ah, &a.s[afu::sprite::spr::kShownH], 2);
            x = ax;
            bottom = ay - ah - 4;
          }
        std::string text = line->text;
        if (const std::string name = host.object_name(line->speaker); !name.empty()) text = name + ": " + text;
        draw_box(canvas, *font, x, std::max(bottom, 40), wrap(*font, text, 300), style);
      } else if (const auto* menu = host.runner.menu()) {
        int bottom = 396;
        for (std::size_t k = menu->size(); k-- > 0;) {
          const auto box = draw_box(canvas, *font, 320, bottom, wrap(*font, (*menu)[k], 560), style);
          menu_boxes.insert(menu_boxes.begin(), box);
          bottom = box[1] - 2;
        }
      } else if (!host.runner.busy() && mouse_y >= 0 && mouse_y < 400) {
        const std::int32_t id = host.object_at(mouse_x, mouse_y);
        if (id >= 0) {
          const std::string name = host.object_name(id);
          if (!name.empty() && name[0] != '[') draw_text(canvas, *font, mouse_x - text_width(*font, name) / 2, mouse_y - 14, name, style.ink);
        }
      }
    }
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
  if (SDL_getenv("AFU_TRACE")) {
    for (const auto& l : host.runner.said) std::fprintf(stderr, "said [%s] %s\n", host.object_name(l.speaker).c_str(), l.text.c_str());
    for (const auto& u : host.unhandled) std::fprintf(stderr, "not connected: %s\n", u.c_str());
  }
  SDL_DestroyTexture(texture);
  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}
