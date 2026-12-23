// SPDX-License-Identifier: GPL-3.0-or-later
// The look of OpenAFU's own screens (the launcher, enhanced drawing's F1 menu in combat), in the manner of
// a Starfleet computer panel: its colours, rounded frame pieces and pills drawn with SDL's renderer, and
// lettering in Antonio (SIL Open Font License, assets/Antonio-OFL.txt), built into the program. Also the
// list of enhanced drawing's switches both screens offer.
#pragma once

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

#include "afu/enhance/video_pack.h"
#include "display.h"
#include "third_party/stb_truetype.h"

extern "C" {
extern const unsigned char afu_font_antonio[];
extern const unsigned int afu_font_antonio_size;
}

namespace afu::platform::lcars {

// ---- colours of the panel
struct Colour { Uint8 r, g, b; };
constexpr Colour kOrange{255, 153, 0}, kPeach{255, 204, 153}, kLilac{204, 153, 204}, kBlue{153, 153, 255},
    kTan{204, 153, 102}, kRed{221, 102, 102}, kSky{153, 204, 255}, kBlack{0, 0, 0}, kGrey{90, 90, 110};

inline Colour lighter(Colour c) { return {Uint8(c.r + (255 - c.r) / 3), Uint8(c.g + (255 - c.g) / 3), Uint8(c.b + (255 - c.b) / 3)}; }
inline Colour dimmed(Colour c) { return {Uint8(c.r * 2 / 5), Uint8(c.g * 2 / 5), Uint8(c.b * 2 / 5)}; }

// ---- shapes
class Painter {
 public:
  explicit Painter(SDL_Renderer* r) : r_(r) {}
  void rect(float x, float y, float w, float h, Colour c) {
    if (w <= 0 || h <= 0) return;
    SDL_SetRenderDrawColor(r_, c.r, c.g, c.b, 255);
    const SDL_FRect f{x, y, w, h};
    SDL_RenderFillRect(r_, &f);
  }
  // A filled piece of a circle from angle a0 to a1 (radians, y down).
  void arc(float cx, float cy, float rad, float a0, float a1, Colour c) {
    const int n = std::max(6, int(rad * std::fabs(a1 - a0) / 3.0f));
    std::vector<SDL_Vertex> v;
    std::vector<int> idx;
    const SDL_FColor fc{c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, 1.0f};
    v.push_back({{cx, cy}, fc, {0, 0}});
    for (int k = 0; k <= n; ++k) {
      const float a = a0 + (a1 - a0) * float(k) / float(n);
      v.push_back({{cx + rad * std::cos(a), cy + rad * std::sin(a)}, fc, {0, 0}});
      if (k > 0) { idx.push_back(0); idx.push_back(k); idx.push_back(k + 1); }
    }
    SDL_RenderGeometry(r_, nullptr, v.data(), int(v.size()), idx.data(), int(idx.size()));
  }
  void circle(float cx, float cy, float rad, Colour c) { arc(cx, cy, rad, 0, 6.2831853f, c); }
  // A bar with round ends (left and/or right).
  void pill(float x, float y, float w, float h, Colour c, bool round_left = true, bool round_right = true) {
    const float r = h / 2;
    const float l = round_left ? x + r : x, rr = round_right ? x + w - r : x + w;
    rect(l, y, rr - l, h, c);
    if (round_left) arc(x + r, y + r, r, 1.5707963f, 4.712389f, c);
    if (round_right) arc(x + w - r, y + r, r, -1.5707963f, 1.5707963f, c);
  }
  // The frame's corner piece: a column `cw` wide joined to a bar `bh` high by an outer curve `ro` and an
  // inner curve `ri`. At the top left (bar along the top) or, with `bottom`, the bottom left.
  void elbow(float x, float y, float w, float h, float cw, float bh, float ro, float ri, Colour c, bool bottom) {
    auto Y = [&](float yy, float hh) { return bottom ? (2 * y + h) - yy - hh : yy; };
    rect(x, Y(y + ro, h - ro), cw, h - ro, c);            // the column below the curve
    rect(x + ro, Y(y, ro), cw - ro, ro, c);               // beside the curve
    rect(x + ro, Y(y, bh), w - ro, bh, c);                // the bar
    arc(x + ro, bottom ? y + h - ro : y + ro, ro, bottom ? 1.5707963f : 3.1415926f, bottom ? 3.1415926f : 4.712389f, c);
    rect(x + cw, Y(y + bh, ri), ri, ri, c);               // inner curve: filled, then the black cut
    circle(x + cw + ri, bottom ? y + h - bh - ri : y + bh + ri, ri, kBlack);
  }

 private:
  SDL_Renderer* r_;
};

// ---- lettering
class Font {
 public:
  bool init(SDL_Renderer* r, float size) {
    size_ = size;
    constexpr int kAtlas = 1024;
    std::vector<unsigned char> pixels(kAtlas * kAtlas);
    stbtt_pack_context pc;
    if (!stbtt_PackBegin(&pc, pixels.data(), kAtlas, kAtlas, 0, 2, nullptr)) return false;
    const int samples = size > 50 ? 1 : 2;
    stbtt_PackSetOversampling(&pc, samples, samples);
    stbtt_pack_range ranges[2] = {};
    ranges[0].font_size = STBTT_POINT_SIZE(size);
    ranges[0].first_unicode_codepoint_in_range = 32;
    ranges[0].num_chars = 95;
    ranges[0].chardata_for_range = ascii_;
    ranges[1].font_size = STBTT_POINT_SIZE(size);
    ranges[1].first_unicode_codepoint_in_range = 160;
    ranges[1].num_chars = 96;
    ranges[1].chardata_for_range = latin_;
    const int ok = stbtt_PackFontRanges(&pc, afu_font_antonio, 0, ranges, 2);
    stbtt_PackEnd(&pc);
    if (!ok) return false;
    std::vector<Uint32> rgba(pixels.size());
    for (size_t i = 0; i < pixels.size(); ++i) rgba[i] = 0x00ffffffu | Uint32(pixels[i]) << 24;
    tex_ = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, kAtlas, kAtlas);
    if (!tex_) return false;
    SDL_UpdateTexture(tex_, nullptr, rgba.data(), kAtlas * 4);
    SDL_SetTextureBlendMode(tex_, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(tex_, SDL_SCALEMODE_LINEAR);
    stbtt_fontinfo info;
    stbtt_InitFont(&info, afu_font_antonio, 0);
    int x0, y0, x1, y1;
    const float scale = stbtt_ScaleForMappingEmToPixels(&info, size);
    stbtt_GetCodepointBox(&info, 'H', &x0, &y0, &x1, &y1);
    cap_ = float(y1) * scale;
    return true;
  }
  ~Font() { if (tex_) SDL_DestroyTexture(tex_); }
  float cap() const { return cap_; }
  float size() const { return size_; }

  float width(const std::string& s) const {
    float x = 0, y = 0;
    for (char32_t c : decode(s)) {
      stbtt_aligned_quad q;
      stbtt_GetPackedQuad(chars(c), 1024, 1024, index(c), &x, &y, &q, 0);
    }
    return x;
  }
  // Draws `s` with its baseline at y.
  void draw(SDL_Renderer* r, const std::string& s, float x, float y, Colour c) const {
    SDL_SetTextureColorMod(tex_, c.r, c.g, c.b);
    for (char32_t ch : decode(s)) {
      stbtt_aligned_quad q;
      stbtt_GetPackedQuad(chars(ch), 1024, 1024, index(ch), &x, &y, &q, 0);
      const SDL_FRect src{q.s0 * 1024, q.t0 * 1024, (q.s1 - q.s0) * 1024, (q.t1 - q.t0) * 1024};
      const SDL_FRect dst{q.x0, q.y0, q.x1 - q.x0, q.y1 - q.y0};
      if (dst.w > 0 && dst.h > 0) SDL_RenderTexture(r, tex_, &src, &dst);
    }
  }
  // Splits text into lines no wider than `w`.
  std::vector<std::string> wrap(const std::string& text, float w) const {
    std::vector<std::string> lines;
    std::string line, word;
    auto flush_word = [&] {
      if (word.empty()) return;
      const std::string trial = line.empty() ? word : line + " " + word;
      if (!line.empty() && width(trial) > w) { lines.push_back(line); line = word; }
      else line = trial;
      while (width(line) > w && line.size() > 1) {  // a single over-long word (a path): break it
        size_t cut = line.size() - 1;
        auto within = [&](size_t at) { return (static_cast<unsigned char>(line[at]) & 0xc0) == 0x80; };  // a letter's second byte
        while (cut > 1 && (within(cut) || width(line.substr(0, cut)) > w)) --cut;
        while (cut < line.size() && within(cut)) ++cut;
        if (cut == line.size()) break;
        lines.push_back(line.substr(0, cut));
        line = line.substr(cut);
      }
      word.clear();
    };
    for (char ch : text) {
      if (ch == ' ') flush_word();
      else if (ch == '\n') { flush_word(); lines.push_back(line); line.clear(); }
      else word += ch;
    }
    flush_word();
    if (!line.empty()) lines.push_back(line);
    return lines;
  }

 private:
  static std::u32string decode(const std::string& s) {
    std::u32string out;
    for (size_t i = 0; i < s.size();) {
      const unsigned char c = static_cast<unsigned char>(s[i]);
      char32_t cp = '?';
      int n = 1;
      if (c < 0x80) cp = c;
      else if ((c >> 5) == 6 && i + 1 < s.size()) { cp = char32_t(c & 0x1f) << 6 | (s[i + 1] & 0x3f); n = 2; }
      else if ((c >> 4) == 14 && i + 2 < s.size()) { cp = char32_t(c & 0x0f) << 12 | char32_t(s[i + 1] & 0x3f) << 6 | (s[i + 2] & 0x3f); n = 3; }
      else if ((c >> 3) == 30) n = 4;
      if (cp == 0x2013 || cp == 0x2014) cp = '-';
      else if (cp == 0x2018 || cp == 0x2019) cp = '\'';
      out.push_back(cp);
      i += size_t(n);
    }
    return out;
  }
  const stbtt_packedchar* chars(char32_t c) const { return (c >= 160 && c < 256) ? latin_ : ascii_; }
  int index(char32_t c) const {
    if (c >= 160 && c < 256) return int(c - 160);
    if (c >= 32 && c < 127) return int(c - 32);
    return '?' - 32;
  }
  SDL_Texture* tex_ = nullptr;
  stbtt_packedchar ascii_[95] = {}, latin_[96] = {};
  float size_ = 0, cap_ = 0;
};


// The baseline that puts a line of capitals in `f` in the middle of a button from y, h high.
inline float middle(const Font& f, float y, float h) { return std::round(y + h / 2 + f.cap() / 2); }

// One switch of OpenAFU's enhancements: its group and name, its value as shown, what a click does, what
// it does (shown when pointed at), whether it applies with the others as they are (null: always), and
// the section it belongs to. The sections each get a page of their own (in the launcher and in combat's
// F1 menu): GRAPHICS today; later enhancements that are not about drawing (dialogue boxes, managing
// inventory, ...) come in sections of their own. GRAPHICS' switches only apply with enhanced drawing.
struct Toggle {
  const char* group;
  const char* name;
  std::function<std::string()> value;
  std::function<void()> next;
  const char* about;
  std::function<bool()> applies;
  const char* section = "GRAPHICS";
};
inline constexpr const char* kGraphics = "GRAPHICS";
// The switches, changing `settings`; `videos` are the video packs to choose from (both must outlive the switches).
std::vector<Toggle> enhancement_toggles(GraphicsSettings& settings, const std::vector<afu::enhance::VideoPack>& videos);
// The sections the switches belong to, in their order.
std::vector<std::string> toggle_sections(const std::vector<Toggle>& toggles);
// The big heading of a section's page.
std::string section_heading(const std::string& section);

// Where each switch of `section` goes: in `columns` columns of width `w` from x, rows `row_h` high from
// y, a heading above each group; heads get (name, baseline). The other sections' switches get empty
// boxes. Returns the y below the last row.
float lay_out_toggles(const std::vector<Toggle>& toggles, const std::string& section, float x, float y, float w,
                      int columns, float row_h, std::vector<SDL_FRect>& boxes,
                      std::vector<std::pair<std::string, float>>& heads);

}  // namespace afu::platform::lcars
