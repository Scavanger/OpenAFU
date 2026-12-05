// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/away/speech.h"

#include <algorithm>
#include <array>

namespace afu::away {

std::uint8_t nearest(const FullPalette& pal, int r, int g, int b) {
  int best = 0, best_d = 1 << 30;
  for (int i = 0; i < 256; ++i) {
    const int dr = pal[std::size_t(i)].r - r, dg = pal[std::size_t(i)].g - g, db = pal[std::size_t(i)].b - b;
    const int d = dr * dr + dg * dg + db * db;
    if (d < best_d) { best_d = d; best = i; }
  }
  return std::uint8_t(best);
}

int text_width(const Font& f, const std::string& s) {
  int w = 0;
  for (unsigned char ch : s) if (const FontGlyph* g = f.glyph(ch)) w += g->width + 1;
  return w;
}

std::vector<std::string> wrap(const Font& f, const std::string& text, int width) {
  std::vector<std::string> lines;
  std::string line, word;
  auto flush_word = [&] {
    if (word.empty()) return;
    const std::string trial = line.empty() ? word : line + " " + word;
    if (!line.empty() && text_width(f, trial) > width) { lines.push_back(line); line = word; }
    else line = trial;
    word.clear();
  };
  for (char ch : text) {
    if (ch == ' ' || ch == '\n') { flush_word(); if (ch == '\n') { lines.push_back(line); line.clear(); } }
    else word += ch;
  }
  flush_word();
  if (!line.empty()) lines.push_back(line);
  return lines;
}

void draw_text(sprite::Canvas& c, const Font& f, int x, int y, const std::string& s, std::uint8_t ink) {
  for (unsigned char ch : s) {
    const FontGlyph* g = f.glyph(ch);
    if (!g) continue;
    for (int gy = 0; gy < f.height; ++gy)
      for (int gx = 0; gx < g->width; ++gx) {
        const std::uint8_t v = g->pixels[std::size_t(gy * g->width + gx)];
        if (!v) continue;
        const int px = x + gx, py = y + gy;
        if (px < 0 || px >= 640 || py < 0 || py >= 480) continue;
        c.pixels[std::size_t(py * 640 + px)] = f.type == 0 ? ink : v;
      }
    x += g->width + 1;
  }
}

std::array<int, 4> draw_box(sprite::Canvas& c, const Font& f, int x, int bottom, const std::vector<std::string>& lines,
                            const TextStyle& st) {
  int w = 0;
  for (const auto& l : lines) w = std::max(w, text_width(f, l));
  const int lh = f.height + 2;
  const int bw = w + 12, bh = int(lines.size()) * lh + 8;
  int left = std::clamp(x - bw / 2, 2, 638 - bw), top = std::clamp(bottom - bh, 2, 398 - bh);
  for (int yy = top; yy < top + bh; ++yy)
    for (int xx = left; xx < left + bw; ++xx) {
      const bool edge = yy == top || yy == top + bh - 1 || xx == left || xx == left + bw - 1;
      c.pixels[std::size_t(yy * 640 + xx)] = edge ? st.edge : st.box;
    }
  for (std::size_t k = 0; k < lines.size(); ++k) draw_text(c, f, left + 6, top + 4 + int(k) * lh, lines[k], st.ink);
  return {left, top, left + bw, top + bh};
}

}  // namespace afu::away
