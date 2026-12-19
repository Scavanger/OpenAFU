// SPDX-License-Identifier: GPL-3.0-or-later
#include "launcher_fx.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "lcars.h"

namespace afu::platform {
namespace {
using namespace lcars;
constexpr float tau = 6.28318531f;

// A periodic height field, so the join never shows as the globe rotates.
float terrain(float u, float v) {
  float sum = 0, gain = 1;
  for (int n = 8; n <= 256; n *= 2) {
    auto value = [n](int x, int y) {
      Uint32 h = Uint32(x % n) * 0x9e3779b9u + Uint32(y) * 0x85ebca6bu;
      h ^= h >> 16;
      h *= 0x7feb352du;
      h ^= h >> 15;
      return float(h & 65535) / 32768.f - 1.f;
    };
    const float x = u * n, y = v * n * .5f;
    const int i = int(x), j = int(y);
    auto smooth = [](float t) { return t * t * (3 - 2 * t); };
    auto row = [&](int k) { return std::lerp(value(i, k), value(i + 1, k), smooth(x - i)); };
    sum += gain * std::lerp(row(j), row(j + 1), smooth(y - j));
    gain *= .56f;
  }
  return sum;
}

constexpr int slices = 64, bands = 40;
}  // namespace

OrbitalDisplay::OrbitalDisplay(SDL_Renderer* renderer) : renderer_(renderer) {
  // Two adjacent copies let the UVs scroll without texture wrapping support.
  constexpr int w = 768, h = 384;
  surface_ = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, 2 * w, h);
  if (!surface_) return;
  std::vector<Uint32> pixels(2 * w * h);
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      float z = terrain(float(x) / w, float(y) / h);
      Uint32 col = z > .58f   ? 0xaee6ff
                   : z > .23f ? 0x74b5f6
                   : z > .16f ? 0x518bd5
                   : z > .07f ? 0x2356a3
                   : z > -.4f ? 0x183d80
                              : 0x122d6a;
      if (x % 32 == 0 || y % 32 == 0) col = ((col >> 1) & 0x7f7f7f) + 0x58727f;
      pixels[y * 2 * w + x] = pixels[y * 2 * w + x + w] = col | 0xff000000u;
    }
  }
  SDL_UpdateTexture(surface_, nullptr, pixels.data(), 2 * w * 4);
  SDL_SetTextureScaleMode(surface_, SDL_SCALEMODE_LINEAR);
  mesh_.resize((slices + 1) * (bands + 1));
  for (int j = 0; j < bands; ++j)
    for (int i = 0; i < slices; ++i) {
      int a = j * (slices + 1) + i, b = a + slices + 1;
      triangles_.insert(triangles_.end(), {a, a + 1, b, b, a + 1, b + 1});
    }
}

OrbitalDisplay::~OrbitalDisplay() {
  if (surface_) SDL_DestroyTexture(surface_);
}

void OrbitalDisplay::draw(float cx, float cy, float r, float t) {
  Painter p(renderer_);
  auto stroke = [&](SDL_FPoint a, SDL_FPoint b, Colour c) {
    SDL_SetRenderDrawColor(renderer_, c.r, c.g, c.b, 255);
    SDL_RenderLine(renderer_, a.x, a.y, b.x, b.y);
  };
  auto polar = [&](float angle, float distance) {
    return SDL_FPoint{cx + r * distance * std::cos(angle), cy + r * distance * std::sin(angle)};
  };
  const Colour grid{52, 76, 124};
  // Sparse, repeatable star positions. Keep the orbit and bearing scale clear.
  Uint32 seed = 1701;
  auto random = [&] {
    seed = seed * 1664525u + 1013904223u;
    return float(seed >> 8) / 16777216.f;
  };
  for (int i = 0; i < 170; ++i) {
    const float x = (random() - .5f) * 3.48f, y = (random() - .5f) * 2.64f;
    if (x * x + y * y < 1.47f * 1.47f) continue;
    float sx = cx + r * x, sy = cy + r * y;
    if (i % 13 == 0) {
      stroke({sx - 3, sy}, {sx + 3, sy}, kBlue);
      stroke({sx, sy - 3}, {sx, sy + 3}, kBlue);
    } else
      p.rect(sx, sy, 2, 2, i % 5 ? grid : kSky);
  }
  // Bearing marks and a few broken arcs of the instrument bezel.
  for (int k = 0; k < 120; ++k) {
    const float a = tau * k / 120;
    stroke(polar(a, 1.28f), polar(a, k % 10 ? 1.32f : 1.4f), k % 10 ? grid : kPeach);
  }
  for (int k = 0; k < 360; ++k) {
    float a = tau * k / 360;
    if (k % 90 < 75) stroke(polar(a, 1.18f), polar(a + tau / 360, 1.18f), grid);
    if (k % 90 < 24) stroke(polar(a, 1.23f), polar(a + tau / 360, 1.23f), kBlue);
  }
  auto orbit = [&](float a) {
    float x = 1.82f * std::cos(a), y = .49f * std::sin(a);
    return SDL_FPoint{cx + r * (.94f * x + .342f * y), cy + r * (.94f * y - .342f * x)};
  };
  auto track = [&](int half) {
    for (int i = 0; i < 160; ++i) {
      float a = (half + i / 160.f) * tau / 2;
      stroke(orbit(a), orbit(a + tau / 320), half ? kTan : kPeach);
    }
    const float a = std::fmod(.44f + t * .28f, tau);
    if (int(a * 2 / tau) == half) {
      auto node = orbit(a);
      p.circle(node.x, node.y, 9, kBlack);
      p.circle(node.x, node.y, 6, kOrange);
      p.circle(node.x, node.y, 3, kPeach);
    }
  };
  track(1);
  p.circle(cx, cy, r + 2, kSky);
  if (surface_) {
    const float rotation = std::fmod(.08f + t / 105.f, 1.f);
    for (int j = 0; j <= bands; ++j) {
      float v = float(j) / bands, lat = (v - .5f) * tau / 2;
      for (int i = 0; i <= slices; ++i) {
        float u = float(i) / slices, lon = (u - .5f) * tau / 2;
        float x = std::cos(lat) * std::sin(lon), y = std::sin(lat), z = std::cos(lat) * std::cos(lon);
        float light = .19f + .81f * std::max(0.f, .62f * z - .68f * x - .39f * y);
        mesh_[j * (slices + 1) + i] = {{cx + r * (.966f * x + .259f * y), cy + r * (.966f * y - .259f * x)},
                                       {light, light, std::min(1.f, light + .18f), 1},
                                       {(rotation + u * .5f) * .5f, v}};
      }
    }
    SDL_RenderGeometry(renderer_, surface_, mesh_.data(), int(mesh_.size()), triangles_.data(), int(triangles_.size()));
  } else
    p.circle(cx, cy, r, grid);
  track(0);
}

ConsoleAudio::~ConsoleAudio() {
  if (stream_) SDL_DestroyAudioStream(stream_);
  if (initialized_) SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

void ConsoleAudio::silence() {
  if (stream_) SDL_ClearAudioStream(stream_);
}

void ConsoleAudio::play(Cue cue) {
  constexpr int rate = 48000;
  if (!attempted_) {
    attempted_ = true;
    initialized_ = SDL_InitSubSystem(SDL_INIT_AUDIO);
    if (!initialized_) return;
    const SDL_AudioSpec spec{SDL_AUDIO_F32, 1, rate};
    stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (stream_) SDL_ResumeAudioStreamDevice(stream_);
  }
  if (!stream_) return;
  // Short, quiet two-oscillator chirps. Taper both ends to avoid clicks.
  std::vector<float> samples;
  auto note = [&](float hz, int ms) {
    int count = rate * ms / 1000;
    for (int i = 0; i < count; ++i) {
      float sec = float(i) / rate, phase = tau * hz * sec;
      float gain = .082f * std::min(1.f, sec * 400) * std::pow(1.f - float(i) / (count - 1), 2.f);
      samples.push_back(gain * (std::sin(phase) + .23f * std::sin(phase * 2.01f)));
    }
  };
  switch (cue) {
    case Page:
      note(880, 38);
      note(1320, 64);
      break;
    case Select:
      note(1175, 76);
      break;
    case Deselect:
      note(784, 76);
      break;
    case Found:
      note(659, 60);
      note(988, 94);
      break;
    case Failed:
      note(440, 78);
      note(330, 105);
      break;
    case Engage:
      note(587, 42);
      note(880, 46);
      note(1175, 80);
      break;
  }
  if (SDL_GetAudioStreamQueued(stream_) > rate * int(sizeof(float)) / 5) silence();
  SDL_PutAudioStreamData(stream_, samples.data(), int(samples.size() * sizeof(float)));
  SDL_FlushAudioStream(stream_);
}
}  // namespace afu::platform
