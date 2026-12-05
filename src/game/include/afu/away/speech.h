// Text on the away-team screen: speech boxes and the choice list. A first version: the layout of the
// original's boxes (lib/newwins.cpp 0x1e3d0) is not matched yet, only what they say and how long they
// stay up (0x1e3d0: clock + (length / 12) * 150).
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "afu/bitmaps.h"
#include "afu/palette.h"
#include "afu/sprite/render.h"

namespace afu::away {

struct TextStyle {
  std::uint8_t ink = 255, box = 0, edge = 255;
};

// Nearest palette entry to a colour.
std::uint8_t nearest(const FullPalette& pal, int r, int g, int b);
// Splits text into lines at most `width` pixels wide.
std::vector<std::string> wrap(const Font& f, const std::string& text, int width);
int text_width(const Font& f, const std::string& s);
void draw_text(sprite::Canvas& c, const Font& f, int x, int y, const std::string& s, std::uint8_t ink);
// A box with the lines in it, centred on x, its bottom at `bottom` (kept on the screen above the panel).
// Returns the box (left, top, right, bottom).
std::array<int, 4> draw_box(sprite::Canvas& c, const Font& f, int x, int bottom, const std::vector<std::string>& lines,
                            const TextStyle& st);
// How long a line stays up, in clock units (0x1e3d0).
inline std::int32_t speech_time(const std::string& text) { return std::int32_t(text.size() / 12) * 150 + 150; }

}  // namespace afu::away
