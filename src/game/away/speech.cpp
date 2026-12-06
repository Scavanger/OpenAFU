// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/away/speech.h"

#include <cstring>
#include <algorithm>

#include "afu/away/panel.h"

namespace afu::away {

std::optional<SpeechArt> load_speech_art(const LoadedRoom& r) {
  auto d = find_game_file(r.folders, "dialog.mrg");
  auto f = find_game_file(r.folders, "font2.fon");
  auto f0 = find_game_file(r.folders, "font0.fon");
  if (!d || !f || !f0) return std::nullopt;
  auto pics = parse_mrg(*d);
  auto font = parse_font(*f);
  auto small = parse_font(*f0);
  if (!pics || pics->size() < 9 || !font || !small) return std::nullopt;
  SpeechArt a;
  a.dialog = std::move(*pics);
  a.font = std::move(*font);
  a.small = std::move(*small);
  const IndexedBitmap& frame = a.dialog[8];
  a.fill = frame.pixels[std::size_t(frame.height / 2) * frame.width + frame.width / 2];
  return a;
}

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
  for (unsigned char ch : s) if (const FontGlyph* g = f.glyph(ch)) w += g->width;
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
        if (px < 0 || px >= c.width || py < 0 || py >= c.height) continue;
        c.pixels[std::size_t(py * c.width + px)] = f.type == 0 ? ink : v;
      }
    x += g->width;
  }
}

void draw_frame(sprite::Canvas& c, const SpeechArt& art, int left, int top, int width, int height) {
  for (int y = top + 4; y < top + height - 4; ++y)
    for (int x = left + 4; x < left + width - 4; ++x)
      if (x >= 0 && x < c.width && y >= 0 && y < c.height) c.pixels[std::size_t(y * c.width + x)] = art.fill;
  const int right = left + width - 8, bottom = top + height - 8;
  for (int x = left + 8; x < right; x += 8) {
    blit(c, art.dialog[4], std::min(x, right - 8), top);
    blit(c, art.dialog[5], std::min(x, right - 8), bottom);
  }
  for (int y = top + 8; y < bottom; y += 8) {
    blit(c, art.dialog[6], left, std::min(y, bottom - 8));
    blit(c, art.dialog[7], right, std::min(y, bottom - 8));
  }
  blit(c, art.dialog[0], left, top);
  blit(c, art.dialog[1], right, top);
  blit(c, art.dialog[2], left, bottom);
  blit(c, art.dialog[3], right, bottom);
}

void draw_speech(sprite::Canvas& c, const SpeechArt& art, const std::vector<std::string>& lines, Actor* portrait,
                 SpriteBank& bank, int left, int top_at, int bottom) {
  int w = 0;
  for (const auto& l : lines) w = std::max(w, text_width(art.font, l));
  const int n = std::max<int>(1, int(lines.size()));
  // one or two lines: 64 + 24 per line with the text centred (the minimum size of 0x1e3d0);
  // three or more: 26 above the text, 24 below (measured with five lines); the bottom stays above 211
  const int width = (w + 53 + 7) / 8 * 8;
  left = std::min(left, 640 - width);
  const int height = n <= 2 ? 64 + 24 * n : 24 * n + 42;
  const int top = std::min(top_at, bottom - height);
  const int text_top = n <= 2 ? top + 35 - 8 * (n - 1) : top + 26;
  draw_frame(c, art, left, top, width, height);
  for (int k = 0; k < int(lines.size()); ++k) draw_text(c, art.font, left + 37, text_top + 24 * k, lines[std::size_t(k)]);
  // the head's frame sits at half the box's height (0x1e3d0: window at -25, height / 2 - 19), the head
  // 54 below the frame's top
  const int frame_y = top + height / 2 - 27;
  blit(c, art.dialog[8], left - 23, frame_y);
  if (portrait) {
    Actor a = *portrait;
    const std::int16_t x = std::int16_t(left + kSpeechHeadX - 181), y = std::int16_t(frame_y + 54);
    std::memcpy(&a.s[sprite::spr::kX], &x, 2);
    std::memcpy(&a.s[sprite::spr::kY], &y, 2);
    sprite::draw_sprite(c, a.s, bank);
  }
}

std::vector<std::array<int, 4>> draw_requester(sprite::Canvas& c, const SpeechArt& art, const std::string& text,
                                               const std::vector<std::string>& buttons, Actor* icon, SpriteBank& bank,
                                               std::uint8_t square, int left, int top) {
  // 0x1ffb2 (lib/newwins.cpp), measured on "Do you wish to contact the ship?" / Hail / Ignore:
  // the speech frame, the text 37 in, the buttons (a 14x12 square, the label 22 further) 90 down
  const int width = (text_width(art.font, text) + 53 + 7) / 8 * 8, height = 120;
  draw_frame(c, art, left, top, width, height);
  draw_text(c, art.font, left + 37, top + kRequesterTextDown, text);
  blit(c, art.dialog[8], left - 23, top + kRequesterIconDown);
  if (icon) sprite::draw_sprite(c, icon->s, bank);
  std::vector<std::array<int, 4>> boxes;
  static const int kButtonX[2] = {71, 183};
  for (std::size_t k = 0; k < buttons.size() && k < 2; ++k) {
    const int x = left + kButtonX[k], y = top + 90;
    for (int yy = 0; yy < 12; ++yy)
      for (int xx = 0; xx < 14; ++xx) c.pixels[std::size_t(y + yy) * 640 + std::size_t(x + xx)] = square;
    draw_text(c, art.font, x + 22, y + kRequesterLabelDown, buttons[k]);
    boxes.push_back({x, y - 2, x + 22 + text_width(art.font, buttons[k]), y + 18});
  }
  return boxes;
}

void draw_status(sprite::Canvas& c, const SpeechArt& art, const std::string& text) { draw_text(c, art.font, 0, 402, text); }

std::vector<std::array<int, 4>> draw_choices(sprite::Canvas& c, const SpeechArt& art, const std::vector<std::string>& choices) {
  std::vector<std::array<int, 4>> boxes(choices.size());
  int bottom = 396;
  for (std::size_t k = choices.size(); k-- > 0;) {
    const auto lines = wrap(art.font, choices[k], 520);
    int w = 0;
    for (const auto& l : lines) w = std::max(w, text_width(art.font, l));
    const int width = (w + 32 + 7) / 8 * 8, height = 16 + 24 * int(lines.size());
    const int left = 320 - width / 2, top = bottom - height;
    draw_frame(c, art, left, top, width, height);
    for (std::size_t l = 0; l < lines.size(); ++l) draw_text(c, art.font, left + 16, top + 8 + 24 * int(l), lines[l]);
    boxes[k] = {left, top, left + width, top + height};
    bottom = top - 2;
  }
  return boxes;
}

}  // namespace afu::away
