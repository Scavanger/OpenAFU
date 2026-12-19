// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <SDL3/SDL.h>

#include <filesystem>
#include <string>

namespace afu::platform {

// F11 keeps a desktop window on the current monitor, including during films.
void toggle_borderless(SDL_Window* window, bool repeat = false);

// Exclude any offscreen WGL padding from game layout and screenshots.
int visible_width(SDL_Window* window, int pixel_width);
inline void drawable_size(SDL_Window* window, int& width, int& height) {
  SDL_GetWindowSizeInPixels(window, &width, &height);
  width = visible_width(window, width);
}

// The launcher and the game share one SDL window, but have separate preferences.
// Sizes are SDL window units, not drawable pixels (which depend on desktop DPI).
struct WindowState {
  enum class Mode { Windowed, Maximized, Fullscreen };
  int width = 0, height = 0;
  Mode mode = Mode::Windowed;

  static WindowState parse(const std::string& value);
  std::string value() const;
  void fit(int available_w, int available_h);
  void start(SDL_Window* window, bool launcher, const WindowState* previous = nullptr);
  void finish(const std::filesystem::path& ini, const std::string& key);

 private:
  SDL_Window* window_ = nullptr;
  void capture();
  static bool SDLCALL watch(void* data, SDL_Event* event);
};

}  // namespace afu::platform
