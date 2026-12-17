// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cstdint>
#include <span>
#include <vector>

#include "afu/sprite/render.h"

namespace afu::sprite {

// Keep room coordinates unchanged. A left-side control has a negative x, the
// right strip starts at 640. The same pixel rectangle drives GL and input.
struct Layout {
  int x = 0, y = 0, w = 640, h = 480, pad = 0;
  static Layout fit(int width, int height, bool wide = true) {
    if (width < 2 || height < 2) return {};
    const int w = std::min(width, height * 4 / 3);
    const int h = std::min(height, width * 3 / 4);
    const int x = (width - w) / 2;
    // Round inwards for whole controls. Bound the allocation during extreme resizes.
    const int pad = wide ? int(std::min<std::int64_t>(1728, std::int64_t(x) * 640 / w)) : 0;
    return {x, (height - h) / 2, w, h, pad};
  }
  float game_x(float px) const { return (px - float(x)) * 640.f / float(w); }
  float game_y(float py) const { return (py - float(y)) * 480.f / float(h); }
  // Screens opt individual elements into the margins. Fixed art uses Room,
  // movable boxes use Canvas, side controls can occupy either strip.
  enum class Area { Room, Canvas, Left, Right };
  struct Bounds {
    int begin, end;
    int place(int x, int width) const { return std::clamp(x, begin, std::max(begin, end - width)); }
    bool contains(int x) const { return x >= begin && x < end; }
  };
  Bounds bounds(Area area) const {
    switch (area) {
      case Area::Canvas: return {left(), right()};
      case Area::Left: return {left(), 0};
      case Area::Right: return {640, right()};
      default: return {0, 640};
    }
  }
  int left() const { return -pad; }
  int right() const { return 640 + pad; }  // exclusive
  bool contains(int px, int py) const { return bounds(Area::Canvas).contains(px) && py >= 0 && py < 480; }
  static bool room(int px, int py) { return px >= 0 && px < 640 && py >= 0 && py < 480; }
};

// Capture actual writes, including opaque pixels identical to the layer below.
// Keep the 640x480 composite for transitions, game logic and reference checks.
struct Layers {
  std::vector<std::uint8_t> background;
  std::vector<std::uint16_t> actors, ui;
  int pad = 0;
  int width() const { return 640 + 2 * pad; }

  void begin(Canvas& c, const Layout& layout, std::span<const std::uint8_t> picture) {
    pad = layout.pad;
    background.assign(picture.begin(), picture.end());
    background.resize(640 * 480);
    actors.assign(640 * 480, 0);
    ui.assign(std::size_t(width()) * 480, 0);
    c.plane = actors;
    c.pad = 0;
  }
  void interface(Canvas& c) {
    c.plane = ui;
    c.pad = pad;
  }
  // Engineering, the library computer and frozen transitions supply a complete picture.
  void replace(Canvas& c) {
    background = c.pixels;
    std::fill(actors.begin(), actors.end(), 0);
    std::fill(ui.begin(), ui.end(), 0);
    interface(c);
  }
};

}  // namespace afu::sprite
