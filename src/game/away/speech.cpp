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
  // 0x5efac: a line grows a letter at a time while it is narrower than `width`, then goes back to the
  // last space (none: three letters back); a line break ends the line and adds an empty one; spaces
  // at the start of a line are skipped (the ctype table's space class, 0x102880 bit 2)
  auto space = [](char ch) { return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == '\v' || ch == '\f'; };
  auto end = [](char ch) { return ch == 0 || ch == '\r' || ch == '\n'; };
  const std::size_t n = text.size();
  auto at = [&](std::size_t k) { return k < n ? text[k] : char(0); };
  std::vector<std::string> lines;
  std::size_t p = 0;
  while (space(at(p))) ++p;
  if (at(p) == 0) return {std::string()};
  while (at(p) != 0) {
    std::size_t len = 1, q = p;
    while (text_width(f, text.substr(p, len)) < width) {
      ++len;
      ++q;
      if (end(at(q))) break;
    }
    std::size_t take = len - 1;
    if (!end(at(q))) {
      std::size_t k = len - 2;
      while (!space(at(p + k)) && k != 0) --k;
      take = k == 0 ? len - 3 : k;
    }
    lines.push_back(text.substr(p, take));
    p += take;
    if (at(q) == '\r' || at(q) == '\n') lines.emplace_back();
    while (space(at(p))) ++p;
  }
  return lines;
}

// word-by-word wrapping as the tricorder screen was measured with
std::vector<std::string> wrap_words(const Font& f, const std::string& text, int width) {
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
  // the bottom stays above 211 on the away screen
  const int width = (w + 53 + 7) / 8 * 8;
  left = std::min(left, 640 - width);
  // 0x1e3d0: rows 16 + 8 between, 16 above and 12 below inside (more above when under 78), rounded
  // up to 8 (0x1d5cb), + the frame; three or more lines: roundup(24n + 20, 8) + 16, text 24 down
  const int height = n <= 2 ? 64 + 24 * n : (24 * n + 20 + 7) / 8 * 8 + 16;
  const int top = std::min(top_at, bottom - height);
  const int text_top = n <= 2 ? top + 35 - 8 * (n - 1) : top + 24;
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

ChoiceBox layout_choices(const SpeechArt& art, const std::vector<std::string>& choices, int x, int y,
                         std::optional<ChoiceArea> area) {
  ChoiceBox b;
  b.area = area;
  if (!area) {
    // rows 16 high, 5 between lines, 2 padding sides 8 left / 37 right (the button), 16 top / 12 bottom;
    // between choices 16 * 3 / 2 - 5; at most 250 high; the inside rounded up to 8 (0x1d5cb, style 0x102f1c)
    int w = 0, h = 0;
    for (std::size_t k = 0; k < choices.size(); ++k) {
      b.lines.push_back(wrap(art.font, choices[k], 320));
      for (const auto& l : b.lines.back()) {
        w = std::max(w, text_width(art.font, l));
        h += 16 + 5;
      }
      if (k + 1 < choices.size()) h += 16 * 3 / 2 - 5;
    }
    h -= 5;
    if (h > 250) h = 250 / 21 * 21;
    b.inner_w = (w + 37 + 8 + 7) / 8 * 8;
    b.inner_h = (h + 12 + 16 + 7) / 8 * 8;
    b.width = b.inner_w + 16;
    b.height = b.inner_h + 16;
    if (x + b.width + 0x1e >= 640) x = 640 - b.width - 0x1e;
    if (y + b.height >= 480) y = 480 - b.height;
    b.x = x;
    b.y = y;
  } else {
    b.x = area->left;
    b.y = area->top;
    b.inner_w = area->right - area->left + 1;
    b.inner_h = area->bottom - area->top + 1 - 5;
    b.width = b.inner_w;
    b.height = b.inner_h;
    for (const auto& c : choices) b.lines.push_back(wrap(art.font, c, b.inner_w));
  }
  return b;
}

void draw_choice_box(sprite::Canvas& c, const SpeechArt& art, const Font* lit, ChoiceBox& b, int mouse_x, int mouse_y) {
  const bool area = b.area.has_value();
  // the text window: inside the frame (8, 8), or the whole area
  const int tx = area ? b.x : b.x + 8, ty = area ? b.y : b.y + 8;
  const int pad_top = area ? 5 : 16, pad_bottom = area ? 5 : 12, pad_left = 8, pad_right = area ? 8 : 37;
  if (!area) {
    draw_frame(c, art, b.x, b.y, b.width, b.height);
  } else {  // 0x1f049: the area cleared
    for (int yy = b.y; yy < b.y + b.height; ++yy)
      for (int xx = b.x; xx < b.x + b.width; ++xx)
        if (xx >= 0 && xx < c.width && yy >= 0 && yy < c.height) c.pixels[std::size_t(yy * c.width + xx)] = 0;
  }
  // 0x1f09b: lines from the scroll position while they fit; each shown choice is a clickable strip
  b.regions.clear();
  int y = pad_top, k = b.first_choice, l = b.first_line, start = y;
  // (the original compares with the text window's bottom in the box's coordinates: + its top inset)
  // In the text area the original shows one line more than that reading gives: measured on the
  // viewscreen (Pentara: the second choice's first line at +63 shows, +84 does not, down stays on).
  const int limit = (area ? 16 : 8) + b.inner_h - (16 + pad_bottom + 8);
  // which choice is under the pointer: found from the strips as they come
  std::vector<std::pair<int, std::vector<std::pair<int, std::string>>>> shown;  // choice, (y, line)
  bool more = false;
  while (k < int(b.lines.size())) {
    const bool fits = y < limit;
    if (!fits || l >= int(b.lines[std::size_t(k)].size())) {  // the choice ends (or the room does)
      b.regions.push_back({tx + pad_left, ty + start, tx + b.inner_w - pad_right, ty + y - 1, k});
      // down stays on while a line is left: the one that did not fit, or another choice
      more = (!fits && l < int(b.lines[std::size_t(k)].size())) || k + 1 < int(b.lines.size());
      start = y;
      y += 16;
      l = 0;
      ++k;
      if (!fits || k >= int(b.lines.size())) break;
      continue;
    }
    if (shown.empty() || shown.back().first != k) shown.push_back({k, {}});
    shown.back().second.push_back({y, b.lines[std::size_t(k)][std::size_t(l)]});
    y += 16 + 5;
    ++l;
  }
  int hover = -1;
  for (const auto& r : b.regions)
    if (mouse_x >= r[0] && mouse_x <= r[2] && mouse_y >= r[1] && mouse_y <= r[3]) hover = r[4];
  std::vector<std::uint8_t> below;  // the text window clips: what lies under it is put back
  const int clip_y = b.y + b.height;
  if (clip_y < c.height) below.assign(c.pixels.begin() + std::ptrdiff_t(clip_y * c.width), c.pixels.end());
  for (const auto& [choice, rows] : shown)
    for (const auto& [ry, text] : rows)
      draw_text(c, (choice == hover && lit) ? *lit : art.font, tx + pad_left, ty + ry, text);
  if (!below.empty()) std::copy(below.begin(), below.end(), c.pixels.begin() + std::ptrdiff_t(clip_y * c.width));
  // the buttons: up off at the top, down off when the last line is shown
  b.up_enabled = b.first_choice != 0 || b.first_line != 0;
  b.down_enabled = more;
  const int cx = area ? b.area->button_x : b.x + 8 + b.inner_w + 4, cy = area ? b.area->button_y : b.y + (8 + b.inner_h + 8) / 2;
  b.up = {cx - 0x1d, cy - 0x1d, cx + 0x1d, cy};
  b.down = {cx - 0x1d, cy + 1, cx + 0x1d, cy + 0x1e};
  const int base = area ? 0x19 : 0xb;
  if (art.dialog.size() > std::size_t(base + 5)) {
    const int up_pic = !b.up_enabled ? 2 : b.pressed == 0 ? 1 : 0, down_pic = !b.down_enabled ? 2 : b.pressed == 1 ? 1 : 0;
    blit(c, art.dialog[std::size_t(base + up_pic)], b.up[0], b.up[1]);
    blit(c, art.dialog[std::size_t(base + 3 + down_pic)], b.down[0], b.down[1]);
  }
}

int choice_box_press(ChoiceBox& b, int x, int y) {
  auto in = [&](const std::array<int, 4>& r) { return x >= r[0] && x <= r[2] && y >= r[1] && y <= r[3]; };
  if (in(b.up)) {  // 0x1ee85: a line back
    if (!b.up_enabled) return -2;
    if (b.first_line > 0) --b.first_line;
    else if (b.first_choice > 0) {
      --b.first_choice;
      b.first_line = int(b.lines[std::size_t(b.first_choice)].size()) - 1;
    }
    return -2;
  }
  if (in(b.down)) {  // 0x1ef76: a line on
    if (!b.down_enabled) return -2;
    if (b.first_line + 1 < int(b.lines[std::size_t(b.first_choice)].size())) ++b.first_line;
    else if (b.first_choice + 1 < int(b.lines.size())) {
      ++b.first_choice;
      b.first_line = 0;
    }
    return -2;
  }
  for (const auto& r : b.regions)
    if (x >= r[0] && x <= r[2] && y >= r[1] && y <= r[3]) return r[4];
  return -1;
}

}  // namespace afu::away
