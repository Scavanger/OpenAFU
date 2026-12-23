// SPDX-License-Identifier: GPL-3.0-or-later
// The texts scripts write on a room's consoles: t_SSWW00.bst (0xb0644).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace afu::away {

// "rec x y w h font" and the lines between two '@'
struct ScreenText {
  int record = -1, x = 0, y = 0, w = 0, h = 0, font = 0;
  std::string text;  // its lines, each but the last ending in '\n'
};
std::vector<ScreenText> parse_screen_texts(const std::vector<std::uint8_t>& file);

}  // namespace afu::away
