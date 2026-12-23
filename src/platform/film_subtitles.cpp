// SPDX-License-Identifier: GPL-3.0-or-later
#include "film_subtitles.h"

#include <algorithm>
#include <utility>

#include "afu/away/load.h"
#include "afu/away/speech.h"
#include "afu/language.h"

namespace afu {

FilmSubtitles::FilmSubtitles(std::vector<Subtitle> list, const std::vector<std::filesystem::path>& folders, const FullPalette& palette, bool smooth)
    : list_(std::move(list)), palette_(palette), smooth_(smooth) {
  if (list_.empty()) return;
  if (const auto f = away::find_game_file(folders, "font3.fon")) font_ = language::font(*f);
}

bool FilmSubtitles::at(std::uint64_t ms) {
  const int k = subtitle_at(list_, std::int64_t(ms));
  if (k == now_) return false;
  now_ = k;
  lines_.clear();
  if (k >= 0)
    for (auto& l : away::wrap_words(*font_, list_[std::size_t(k)].text, 600))
      if (!l.empty()) lines_.push_back(std::move(l));
  return true;
}

void FilmSubtitles::draw(const std::uint32_t*& rgb, int& width, int& height) {
  const bool large = width >= 640;
  const int w = large ? width : width * 2, h = large ? height : height * 2;
  const int k = std::max(1, (w + 320) / 640);  // the picture's pixels to a letter's
  out_.resize(std::size_t(w) * std::size_t(h));
  if (large) std::copy(rgb, rgb + out_.size(), out_.begin());
  for (int y = 0; y < h && !large; ++y)
    for (int x = 0; x < w; ++x) {
      std::uint32_t& to = out_[std::size_t(y) * std::size_t(w) + std::size_t(x)];
      if (!smooth_) { to = rgb[std::size_t(y / 2) * std::size_t(width) + std::size_t(x / 2)]; continue; }
      // between the four nearest pixels' centres, 3 to 1 each way
      const int nx = x / 2, ny = y / 2;
      const int fx = std::clamp(nx + (x & 1 ? 1 : -1), 0, width - 1), fy = std::clamp(ny + (y & 1 ? 1 : -1), 0, height - 1);
      const std::uint32_t a = rgb[ny * width + nx], b = rgb[ny * width + fx], c = rgb[fy * width + nx], d = rgb[fy * width + fx];
      to = 0;
      for (const int s : {0, 8, 16})
        to |= ((((a >> s) & 255) * 9 + ((b >> s) & 255) * 3 + ((c >> s) & 255) * 3 + ((d >> s) & 255) + 8) / 16) << s;
    }
  auto put = [&](int x, int y, std::uint32_t colour) {
    for (int py = std::max(0, y); py < std::min(h, y + k); ++py)
      for (int px = std::max(0, x); px < std::min(w, x + k); ++px) out_[std::size_t(py) * std::size_t(w) + std::size_t(px)] = colour;
  };
  const int step = font_->height + 2;
  // calls f(x, y, level) for the letters' pixels; a letter's darkest colours are its cell, not the letter
  auto letters = [&](auto f) {
    int y = h - k * (14 + step * int(lines_.size()));
    for (const std::string& line : lines_) {
      int x = (w - k * away::text_width(*font_, line)) / 2;
      for (const char ch : line) {
        const FontGlyph* g = font_->glyph(static_cast<unsigned char>(ch));
        if (!g) continue;
        for (int gy = 0; gy < font_->height; ++gy)
          for (int gx = 0; gx < g->width; ++gx) {
            const std::uint8_t v = g->pixels[std::size_t(gy) * g->width + std::size_t(gx)];
            if (!v) continue;
            const Rgb& c = palette_[v];
            const int level = font_->type == 0 ? 255 : std::max({int(c.r), int(c.g), int(c.b)});
            if (level >= 64) f(x + k * gx, y + k * gy, level);
          }
        x += k * g->width;
      }
      y += k * step;
    }
  };
  letters([&](int x, int y, int) {
    for (int dy = -1; dy <= 1; ++dy)
      for (int dx = -1; dx <= 1; ++dx) put(x + k * dx, y + k * dy, 0);
  });
  letters([&](int x, int y, int level) { put(x, y, std::uint32_t(std::min(level, 255)) * 0x010101u); });
  rgb = out_.data();
  width = w;
  height = h;
}

}  // namespace afu
