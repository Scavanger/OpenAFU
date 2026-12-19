// SPDX-License-Identifier: GPL-3.0-or-later
#include "window_state.h"

#include <chrono>
#include <cstdio>
#include <fstream>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

using afu::platform::WindowState;
namespace fs = std::filesystem;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %d %s\n", __LINE__, #c); ++failures; } } while (0)

#ifdef _WIN32
static void test_gl_desktop() {
  using namespace afu::platform;
  auto* w = SDL_CreateWindow("OpenAFU GL test", 720, 480, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN);
  CHECK(w);
  if (!w) return;
  auto ctx = SDL_GL_CreateContext(w);
  CHECK(ctx);
  if (ctx) {
    auto hwnd = static_cast<HWND>(SDL_GetPointerProperty(SDL_GetWindowProperties(w),SDL_PROP_WINDOW_WIN32_HWND_POINTER,nullptr));
    SDL_GL_SetSwapInterval(0);
    int count = 0;
    auto* displays = SDL_GetDisplays(&count);
    for (int i = 0; i < count; ++i) {
      const auto display = displays[i];
      auto* before = SDL_GetCurrentDisplayMode(display);
      CHECK(before);
      if (!before) continue;
      const auto mode = *before;
      auto hdr = [&] { return SDL_GetBooleanProperty(SDL_GetDisplayProperties(display),SDL_PROP_DISPLAY_HDR_ENABLED_BOOLEAN,false); };
      const bool initial_hdr = hdr();
      SDL_Rect bounds{};
      CHECK(SDL_GetDisplayBounds(display, &bounds));
      SDL_SetWindowPosition(w,bounds.x+40,bounds.y+60);
      SDL_SyncWindow(w);
      CHECK(SDL_GL_SwapWindow(w));
      auto start = SDL_GetTicks();
      toggle_borderless(w);
      CHECK(SDL_GL_SwapWindow(w));
      SDL_PumpEvents();
      CHECK(SDL_GL_SwapWindow(w));
      std::printf("GL desktop %dx%d HDR=%d, F11 and two hidden swaps: %llu ms\n",
                  bounds.w,bounds.h,initial_hdr,static_cast<unsigned long long>(SDL_GetTicks()-start));
      CHECK((SDL_GetWindowFlags(w) & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_BORDERLESS)) == SDL_WINDOW_BORDERLESS);
      CHECK(!SDL_GetWindowFullscreenMode(w));
      CHECK(!(GetWindowLongW(hwnd,GWL_STYLE) & (WS_CAPTION | WS_THICKFRAME)));
      RECT rect{};
      CHECK(GetWindowRect(hwnd,&rect) && rect.left == bounds.x && rect.top == bounds.y);
      CHECK(GetClientRect(hwnd,&rect) && rect.right == bounds.w+1 && rect.bottom == bounds.h);
      auto clip = CreateRectRgn(0,0,0,0);
      CHECK(GetWindowRgn(hwnd,clip) == SIMPLEREGION);
      CHECK(PtInRegion(clip,bounds.w-1,bounds.h-1) && !PtInRegion(clip,bounds.w,0));
      int width = 0, height = 0;
      drawable_size(w,width,height);
      std::printf("  client %ld x %ld, visible %d x %d\n",rect.right,rect.bottom,width,height);
      CHECK(width == bounds.w && height == bounds.h);
      auto* after = SDL_GetCurrentDisplayMode(display);
      CHECK(after && after->w == mode.w && after->h == mode.h && after->refresh_rate == mode.refresh_rate);
      CHECK(hdr() == initial_hdr);
      toggle_borderless(w);
      SDL_PumpEvents();
      CHECK(SDL_GL_SwapWindow(w));
      CHECK(GetWindowRgn(hwnd,clip) == ERROR);
      DeleteObject(clip);
      drawable_size(w,width,height);
      CHECK(width == 720 && height == 480);
      CHECK(GetWindowLongW(hwnd,GWL_STYLE) & WS_CAPTION);
      CHECK(hdr() == initial_hdr);
    }
    SDL_free(displays);
    SDL_GL_DestroyContext(ctx);
  }
  SDL_DestroyWindow(w);
}
#endif

int main() {
  for (auto bad : {"", "-1x768,fullscreen", "800x0,windowed", "800x600,unexpected", "9999999999999x480,windowed"})
    CHECK(!WindowState::parse(bad).width);
  auto state = WindowState::parse("3440x1440,fullscreen");
  CHECK(state.value() == "3440x1440,fullscreen");
  state.fit(1720, 1040);
  CHECK(state.value() == "1720x720,fullscreen");
  CHECK(WindowState::parse("960x540,maximized").value() == "960x540,maximized");
  if (!SDL_Init(SDL_INIT_VIDEO)) return 1;
  auto* win = SDL_CreateWindow("Window test", 640, 480, SDL_WINDOW_RESIZABLE);
  if (!win) return 1;
  const auto file = fs::temp_directory_path() /
      ("openafu-window-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".ini");
  std::ofstream(file) << "game=keep me\nlauncherwindow=640x480,windowed\nother=keep me\n";
  auto launcher = WindowState::parse("640x480,windowed");
  launcher.start(win, true);
  SDL_SetWindowSize(win, 800, 500);
  SDL_SyncWindow(win);
  launcher.finish(file, "launcherwindow");
  CHECK(launcher.value() == "800x500,windowed");
  WindowState game;
  game.start(win, false, &launcher);
  SDL_SetWindowSize(win, 720, 480);
  SDL_SyncWindow(win);
  afu::platform::toggle_borderless(win);
  afu::platform::toggle_borderless(win,true);
  SDL_SyncWindow(win);
  game.finish(file, "gamewindow");
  CHECK(game.value() == "720x480,fullscreen");
  auto saved = [&] (const std::string& key) {
    std::ifstream in(file);
    for (std::string s; std::getline(in,s);) if (s.starts_with(key)) return s.substr(key.size());
    return std::string();
  };
  CHECK(saved("game=") == "keep me" && saved("other=") == "keep me");
  auto next = WindowState::parse(saved("launcherwindow="));
  CHECK(next.value() == "800x500,windowed");
  next.start(win, true);
  CHECK(!(SDL_GetWindowFlags(win) & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_BORDERLESS)));
  next.finish(file, "launcherwindow");
  auto restored = WindowState::parse(saved("gamewindow="));
  restored.start(win, false, &next);
  CHECK(SDL_GetWindowFlags(win) & (SDL_WINDOW_BORDERLESS | SDL_WINDOW_FULLSCREEN));
  CHECK(!SDL_GetWindowFullscreenMode(win));
  afu::platform::toggle_borderless(win);
  SDL_SyncWindow(win);
  restored.finish(file, "gamewindow");
  CHECK(saved("gamewindow=") == "720x480,windowed");
  CHECK(saved("launcherwindow=") == "800x500,windowed");
  fs::remove(file);
  SDL_DestroyWindow(win);
#ifdef _WIN32
  if (SDL_strcmp(SDL_GetCurrentVideoDriver(),"windows") == 0) test_gl_desktop();
#endif
  SDL_Quit();
  return failures ? 1 : 0;
}
