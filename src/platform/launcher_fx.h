// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <SDL3/SDL.h>
#include <vector>

namespace afu::platform {

// Source selection works before any of the player's assets are available.
class OrbitalDisplay {
 public:
  explicit OrbitalDisplay(SDL_Renderer* renderer);
  ~OrbitalDisplay();
  void draw(float cx, float cy, float radius, float seconds);

 private:
  SDL_Renderer* renderer_;
  SDL_Texture* surface_ = nullptr;
  std::vector<SDL_Vertex> mesh_;
  std::vector<int> triangles_;
};

class ConsoleAudio {
 public:
  enum Cue { Page, Select, Deselect, Found, Failed, Engage };
  ~ConsoleAudio();
  void play(Cue cue);
  void silence();

 private:
  SDL_AudioStream* stream_ = nullptr;
  bool attempted_ = false, initialized_ = false;
};
}  // namespace afu::platform
