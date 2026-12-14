// SPDX-License-Identifier: GPL-3.0-or-later
// The launcher; see source_picker.h. Drawn with SDL's renderer at 1280 x 960 in the manner of a
// Starfleet computer panel: rounded frame bars, pill-shaped buttons, condensed capitals. The lettering is
// Antonio (SIL Open Font License, assets/Antonio-OFL.txt), built into the program.
#include "source_picker.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "third_party/stb_truetype.h"

extern "C" {
extern const unsigned char afu_font_antonio[];
extern const unsigned int afu_font_antonio_size;
}

namespace afu::platform {

namespace fs = std::filesystem;

namespace {

constexpr float kW = 1280, kH = 960;

fs::path from_utf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }
std::string to_utf8(const fs::path& p) { auto u = p.u8string(); return std::string(u.begin(), u.end()); }

std::string lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

// ---- colours of the panel
struct Colour { Uint8 r, g, b; };
constexpr Colour kOrange{255, 153, 0}, kPeach{255, 204, 153}, kLilac{204, 153, 204}, kBlue{153, 153, 255},
    kTan{204, 153, 102}, kRed{221, 102, 102}, kSky{153, 204, 255}, kBlack{0, 0, 0}, kGrey{90, 90, 110};

Colour lighter(Colour c) { return {Uint8(c.r + (255 - c.r) / 3), Uint8(c.g + (255 - c.g) / 3), Uint8(c.b + (255 - c.b) / 3)}; }
Colour dimmed(Colour c) { return {Uint8(c.r * 2 / 5), Uint8(c.g * 2 / 5), Uint8(c.b * 2 / 5)}; }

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
    stbtt_PackSetOversampling(&pc, 2, 2);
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
        while (cut > 1 && width(line.substr(0, cut)) > w) --cut;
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

// Where a copy of the game is likely to be on this computer: CD drives holding the game's CD, and GOG or
// Steam folders named after the game.
std::vector<std::pair<std::string, fs::path>> likely_places() {
  std::vector<std::pair<std::string, fs::path>> out;
  std::error_code ec;
  auto look_in = [&](const fs::path& root, const std::string& what) {
    for (const auto& e : fs::directory_iterator(root, ec)) {
      std::error_code e2;
      if (!e.is_directory(e2)) continue;
      const std::string name = lower(to_utf8(e.path().filename()));
      if (name.find("final unity") != std::string::npos || name.find("finalunity") != std::string::npos ||
          name.find("final_unity") != std::string::npos)
        out.emplace_back(what, e.path());
    }
  };
#ifdef _WIN32
  wchar_t drives[256];
  const DWORD n = GetLogicalDriveStringsW(255, drives);
  for (const wchar_t* d = drives; n && n < 256 && *d; d += wcslen(d) + 1)
    if (GetDriveTypeW(d) == DRIVE_CDROM) {
      const fs::path p(d);
      if (fs::exists(p / "STTNG.ZIP", ec) || fs::exists(p / "sttng.zip", ec))
        out.emplace_back("CD DRIVE", p);
    }
  for (const char* root : {"C:\\GOG Games", "C:\\Program Files (x86)\\GOG Galaxy\\Games", "C:\\Program Files (x86)\\GOG.com",
                           "C:\\Program Files (x86)\\Steam\\steamapps\\common", "C:\\Program Files\\Steam\\steamapps\\common"})
    look_in(root, std::strstr(root, "Steam") ? "STEAM" : "GOG");
#else
  if (const char* home = SDL_getenv("HOME")) {
    look_in(fs::path(home) / "GOG Games", "GOG");
    look_in(fs::path(home) / ".steam/steam/steamapps/common", "STEAM");
    look_in(fs::path(home) / ".local/share/Steam/steamapps/common", "STEAM");
  }
#endif
  if (out.size() > 2) out.resize(2);
  return out;
}

struct DialogChoice {
  std::atomic<bool> done{false};
  std::string path;
};

void SDLCALL dialog_done(void* user, const char* const* list, int) {
  auto* c = static_cast<DialogChoice*>(user);
  if (list && list[0]) c->path = list[0];
  c->done = true;
}

struct Button {
  SDL_FRect box;
  int id;
};

bool inside(const SDL_FRect& b, float x, float y) { return x >= b.x && y >= b.y && x < b.x + b.w && y < b.y + b.h; }

}  // namespace


bool run_launcher(SDL_Window* window, SDL_Renderer* renderer, const std::string& problem, const std::string& gl_problem,
                  LauncherChoice& io) {
  SDL_SetRenderLogicalPresentation(renderer, int(kW), int(kH), SDL_LOGICAL_PRESENTATION_LETTERBOX);
  SDL_ShowCursor();
  Font title, big, body, small;
  if (!title.init(renderer, 50) || !big.init(renderer, 40) || !body.init(renderer, 27) || !small.init(renderer, 21)) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenAFU", "The launcher could not be drawn.", window);
    return false;
  }
  Painter p(renderer);
  const bool gl_ok = gl_problem.empty();
  if (!gl_ok) io.graphics.enhanced = false;  // (shown as the only choice)
  // places worth offering (CD drives, GOG and Steam folders): only looked for when there is no copy yet
  const auto places = io.game ? std::vector<std::pair<std::string, fs::path>>{} : likely_places();

  enum class State { Waiting, Scanning, Found, Failed };
  State state = io.game ? State::Found : problem.empty() ? State::Waiting : State::Failed;
  std::string detail = io.game ? io.game->description() : problem;
  std::thread scan;
  std::atomic<bool> scan_done{false};
  std::shared_ptr<afu::dos::GameFiles> scanned;
  std::string scan_report;
  fs::path scan_path;
  DialogChoice dialog;
  bool dialog_open = false;

  auto start_scan = [&](const fs::path& path) {
    if (scan.joinable()) scan.join();
    scan_path = path;
    scan_done = false;
    state = State::Scanning;
    detail = to_utf8(path);
    scan = std::thread([&, path] {
      std::string report;
      auto g = afu::dos::GameFiles::detect(path, report);
      scanned = g;
      scan_report = report;
      scan_done = true;
    });
  };

  const float fx = 24, cw = 176;
  const float content_x = 236, content_w = 1004;
  enum { kFolder = 1, kImage, kExit, kEngage, kPageSource, kPageEnhance, kClassic, kEnhanced, kDefaults, kPlace = 10,
         kToggle = 100 };
  // The techniques of enhanced drawing, as buttons that change at a click (grouped as in the plan).
  struct Toggle {
    const char* group;
    const char* name;
    std::function<std::string()> value;
    std::function<void()> next;
    const char* about;
    std::function<bool()> applies;  // (null: always) false: shown dimmed, it needs another setting
  };
  GraphicsSettings& gs = io.graphics;
  const Toggle toggles[] = {
      {"GENERAL", "3D RESOLUTION", [&] { return std::string(gs.full_resolution ? "FULL" : "640 X 480"); },
       [&] { gs.full_resolution = !gs.full_resolution; },
       "Full: the 3D is drawn at your screen's own resolution, sharp at any window size. 640 x 480: drawn at "
       "the original's size and enlarged."},
      {"GENERAL", "SMOOTH EDGES", [&] { return gs.antialiasing ? std::to_string(gs.antialiasing) + "X" : std::string("OFF"); },
       [&] { gs.antialiasing = gs.antialiasing == 0 ? 4 : gs.antialiasing == 4 ? 8 : 0; },
       "Smooths the stair-steps along the edges of ships and other 3D shapes (anti-aliasing). 8x is smoother "
       "still and asks more of the graphics card."},
      {"GENERAL", "STEADY MOTION", [&] { return std::string(gs.subpixel ? "ON" : "OFF"); },
       [&] { gs.subpixel = !gs.subpixel; },
       "Shapes are placed exactly where they are, between pixels, so slow movement glides instead of stepping "
       "a pixel at a time. Off: corners on whole pixels, as the original."},
      {"GENERAL", "FULL COLOUR", [&] { return std::string(gs.true_colour ? "ON" : "OFF"); },
       [&] { gs.true_colour = !gs.true_colour; },
       "Light, haze and see-through parts of the 3D are worked out in millions of colours instead of the "
       "original's 256, so shading has no steps. Needed by the smoothing settings."},
      {"SPACE COMBAT", "PERSPECTIVE", [&] { return std::string(gs.perspective ? "ON" : "OFF"); },
       [&] { gs.perspective = !gs.perspective; },
       "Hull textures and shading follow the ship's shape in depth, instead of sliding and bending as ships "
       "turn (the original's shortcut)."},
      {"SPACE COMBAT", "SHARP STARS", [&] { return std::string(gs.sharp_stars ? "ON" : "OFF"); },
       [&] { gs.sharp_stars = !gs.sharp_stars; },
       "The stars behind a battle are fine round points that glide smoothly as the view turns, instead of "
       "jumping from pixel to pixel."},
      {"SPACE COMBAT", "SMOOTH TEXTURES", [&] { return std::string(gs.smooth_textures ? "ON" : "OFF"); },
       [&] { gs.smooth_textures = !gs.smooth_textures; },
       "Hull textures are smoothed between their dots up close and blended down for distant ships, so they "
       "neither look blocky nor sparkle. Off: the crisp dots of the original.",
       [&] { return gs.true_colour; }},
      {"SPACE COMBAT", "SLANTED SURFACES", [&] { return std::string(gs.anisotropic ? "SHARP" : "SOFT"); },
       [&] { gs.anisotropic = !gs.anisotropic; },
       "With smooth textures: hull surfaces seen at a flat angle stay sharp instead of blurring "
       "(anisotropic filtering).",
       [&] { return gs.true_colour && gs.smooth_textures; }},
      {"SPACE COMBAT", "SMOOTH LIGHTING", [&] { return std::string(gs.smooth_lighting ? "ON" : "OFF"); },
       [&] { gs.smooth_lighting = !gs.smooth_lighting; },
       "Light is worked out for every point of a hull from the shape's curves, and it and the distance haze "
       "change gradually instead of in visible bands.",
       [&] { return gs.true_colour; }},
      {"SPACE COMBAT", "CLEAN CUT-OUTS", [&] { return std::string(gs.clean_cutouts ? "ON" : "OFF"); },
       [&] { gs.clean_cutouts = !gs.clean_cutouts; },
       "With smooth edges: see-through parts of textures, such as shields, get soft edges and fade properly "
       "with distance instead of breaking up.",
       [&] { return gs.true_colour && gs.antialiasing > 0; }},
      {"SPACE COMBAT", "GLOW", [&] { return std::string(gs.glow ? "ON" : "OFF"); },
       [&] { gs.glow = !gs.glow; },
       "Phasers, torpedoes, engines and explosions glow softly. Not in the original; off by default."},
      {"SPACE COMBAT", "NEW TEXTURES", [&] { return std::string(gs.new_textures ? "ON" : "OFF"); },
       [&] { gs.new_textures = !gs.new_textures; },
       "With full colour: hull pictures from the textures folder beside OpenAFU replace the game's, if "
       "you have any (none come with it). See the README.",
       [&] { return gs.true_colour; }},
      {"STAR MAPS", "DRAWN BY CARD", [&] { return std::string(gs.star_maps ? "ON" : "OFF"); },
       [&] { gs.star_maps = !gs.star_maps; },
       "Astrogation's galaxy and sector charts are drawn by the graphics card at your screen's full "
       "resolution. Needed by the other star map settings."},
      {"STAR MAPS", "SMOOTH LINES", [&] { return std::string(gs.smooth_lines ? "ON" : "OFF"); },
       [&] { gs.smooth_lines = !gs.smooth_lines; },
       "Grid lines, course lines and stars are drawn fine and smooth, exactly where they are, instead of "
       "in whole pixels.",
       [&] { return gs.star_maps; }},
      {"STAR MAPS", "SMOOTH PICTURES", [&] { return std::string(gs.filtered_pictures ? "ON" : "OFF"); },
       [&] { gs.filtered_pictures = !gs.filtered_pictures; },
       "The pictures of stars, ships and stations on the charts are smoothed when enlarged or shrunk, and "
       "placed exactly, instead of looking blocky.",
       [&] { return gs.star_maps; }},
      {"STAR MAPS", "DEPTH FADE", [&] { return std::string(gs.depth_fade ? "ON" : "OFF"); },
       [&] { gs.depth_fade = !gs.depth_fade; },
       "Far parts of the charts fade towards the background, so near and far are easier to tell apart.",
       [&] { return gs.star_maps; }},
      {"STAR MAPS", "WHEEL ZOOM", [&] { return std::string(gs.wheel_zoom ? "ON" : "OFF"); },
       [&] { gs.wheel_zoom = !gs.wheel_zoom; },
       "The mouse wheel brings the galaxy or sector chart nearer or takes it further away. Clicks pick what "
       "you see.",
       [&] { return gs.star_maps; }},
      {"STAR MAPS", "SMOOTH TURNING", [&] { return std::string(gs.smooth_turning ? "ON" : "OFF"); },
       [&] { gs.smooth_turning = !gs.smooth_turning; },
       "The charts turn gradually, in parts of a degree, at the original's speed, instead of jumping a "
       "degree at a time.",
       [&] { return gs.star_maps; }},
      {"PLANETS", "DRAWN BY CARD", [&] { return std::string(gs.planets ? "ON" : "OFF"); },
       [&] { gs.planets = !gs.planets; },
       "Astrogation's turning planet is drawn by the graphics card as a smooth round sphere of the "
       "original's own surface. Needed by the other planet settings."},
      {"PLANETS", "SMOOTH SURFACE", [&] { return std::string(gs.smooth_surface ? "ON" : "OFF"); },
       [&] { gs.smooth_surface = !gs.smooth_surface; },
       "The planet's surface is smoothed between its dots and calm towards the edge instead of blocky and "
       "sparkling.",
       [&] { return gs.planets; }},
      {"PLANETS", "SMOOTH SPIN", [&] { return std::string(gs.smooth_spin ? "ON" : "OFF"); },
       [&] { gs.smooth_spin = !gs.smooth_spin; },
       "The planet turns gliding, at the original's speed, instead of in small jumps.",
       [&] { return gs.planets; }},
      {"PLANETS", "SUNLIGHT", [&] { return std::string(gs.planet_light ? "ON" : "OFF"); },
       [&] { gs.planet_light = !gs.planet_light; },
       "The planet is lit by its star, with a day side and a night side. Not in the original; off by "
       "default.",
       [&] { return gs.planets; }},
      {"PLANETS", "RELIEF", [&] { return std::string(gs.planet_relief ? "ON" : "OFF"); },
       [&] { gs.planet_relief = !gs.planet_relief; },
       "With sunlight: the surface's light and dark parts stand out as heights that catch the light.",
       [&] { return gs.planets && gs.planet_light; }},
      {"PLANETS", "ATMOSPHERE", [&] { return std::string(gs.planet_air ? "ON" : "OFF"); },
       [&] { gs.planet_air = !gs.planet_air; },
       "Worlds with air get a thin glowing rim. Not in the original; off by default.",
       [&] { return gs.planets; }},
  };
  const int toggle_count = int(sizeof toggles / sizeof toggles[0]);
  // where each toggle's button is: three columns, a heading above each group, the explanation below
  std::vector<SDL_FRect> toggle_box(static_cast<size_t>(toggle_count));
  std::vector<std::pair<std::string, float>> group_heads;
  float about_y = 684;
  {
    constexpr int kColumns = 3;
    const float space = 16, col_w = (1004 - space * (kColumns - 1)) / kColumns, row_h = 38, gap = 5;
    float ty = 322;  // the top of the next row
    int column = 0;
    const char* group = nullptr;
    for (int k = 0; k < toggle_count; ++k) {
      if (!group || std::strcmp(group, toggles[k].group) != 0) {  // a new group: its name above it
        if (column) {
          ty += row_h + gap;
          column = 0;
        }
        group = toggles[k].group;
        group_heads.push_back({group, ty + 16});
        ty += 24;
      }
      toggle_box[size_t(k)] = {content_x + float(column) * (col_w + space), ty, col_w, row_h};
      if (++column == kColumns) {
        column = 0;
        ty += row_h + gap;
      }
    }
    if (column) ty += row_h + gap;
    about_y = ty + 34;
  }
  enum Page { kSourcePage, kEnhancePage };
  Page page = kSourcePage;
  float mx = -1, my = -1;
  int pressed = 0;
  bool result = false, running = true;
  const Uint64 t0 = SDL_GetTicks();
  // tests: AFU_PICKERSCAN=<path> checks that copy at once; AFU_LAUNCHERPAGE=2 opens the ENHANCEMENTS page;
  // AFU_PICKERMOUSE=x,y puts the pointer there (in the launcher's 1280 x 960);
  // AFU_PICKERSHOT=<ms>,<file.bmp> saves the picture at that time and closes the launcher
  if (const char* s = SDL_getenv("AFU_PICKERSCAN")) start_scan(from_utf8(s));
  if (const char* s = SDL_getenv("AFU_LAUNCHERPAGE"); s && std::atoi(s) == 2) page = kEnhancePage;
  if (const char* s = SDL_getenv("AFU_PICKERMOUSE")) std::sscanf(s, "%f,%f", &mx, &my);  // tests: the pointer there
  int shot_ms = -1;
  std::string shot_file;
  if (const char* s = SDL_getenv("AFU_PICKERSHOT"); s && std::strchr(s, ',')) {
    shot_ms = std::atoi(s);
    shot_file = std::strchr(s, ',') + 1;
  }
  while (running) {
    // ---- what the player did
    std::vector<Button> buttons;
    float y = 318;
    const float places_top = y;
    float choose_y = y;
    buttons.push_back({{fx, 286, cw, 84}, kPageSource});
    buttons.push_back({{fx, 382, cw, 84}, kPageEnhance});
    if (page == kSourcePage) {
      if (!places.empty()) y += 36;
      for (size_t i = 0; i < places.size(); ++i) {
        buttons.push_back({{content_x, y, content_w, 46}, kPlace + int(i)});
        y += 58;
      }
      if (!places.empty()) y += 14;
      choose_y = y;
      buttons.push_back({{content_x, choose_y, 320, 64}, kFolder});
      buttons.push_back({{content_x + 340, choose_y, 360, 64}, kImage});
    } else {
      buttons.push_back({{content_x, 262, 300, 48}, kClassic});
      if (gl_ok) buttons.push_back({{content_x + 320, 262, 300, 48}, kEnhanced});
      buttons.push_back({{content_x + 640, 262, 220, 48}, kDefaults});
      if (gl_ok && io.graphics.enhanced)
        for (int k = 0; k < toggle_count; ++k) buttons.push_back({toggle_box[size_t(k)], kToggle + k});
    }
    buttons.push_back({{846, 826, 180, 52}, kExit});
    buttons.push_back({{1046, 826, 210, 52}, kEngage});
    const bool busy = state == State::Scanning || dialog_open;
    auto clicked = [&](int id) {
      if (id == kExit) { running = false; return; }
      if (id == kPageSource) { page = kSourcePage; return; }
      if (id == kPageEnhance) { page = kEnhancePage; return; }
      if (id == kClassic) { io.graphics.enhanced = false; return; }
      if (id == kEnhanced) { io.graphics.enhanced = gl_ok; return; }
      if (id == kDefaults) { io.graphics = GraphicsSettings{}; if (!gl_ok) io.graphics.enhanced = false; return; }
      if (id >= kToggle && id < kToggle + toggle_count) { toggles[id - kToggle].next(); return; }
      if (busy) return;
      if (id == kEngage) {
        if (state == State::Found) { result = true; running = false; }
        else page = kSourcePage;  // (show what is missing)
        return;
      }
      if (id == kFolder) {
        dialog_open = true;
        dialog.done = false;
        dialog.path.clear();
        SDL_ShowOpenFolderDialog(dialog_done, &dialog, window, nullptr, false);
      } else if (id == kImage) {
        static const SDL_DialogFileFilter filters[] = {{"CD images", "cue;iso;bin;img;gog;inst;dat"}, {"All files", "*"}};
        dialog_open = true;
        dialog.done = false;
        dialog.path.clear();
        SDL_ShowOpenFileDialog(dialog_done, &dialog, window, filters, 2, nullptr, false);
      } else if (id >= kPlace && id < kPlace + int(places.size())) {
        start_scan(places[size_t(id - kPlace)].second);
      }
    };

    SDL_Event e;
    if (SDL_WaitEventTimeout(&e, 40)) {
      do {
        SDL_ConvertEventToRenderCoordinates(renderer, &e);
        if (e.type == SDL_EVENT_QUIT) running = false;
        else if (e.type == SDL_EVENT_MOUSE_MOTION) { mx = e.motion.x; my = e.motion.y; }
        else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
          pressed = 0;
          for (const auto& b : buttons) if (inside(b.box, e.button.x, e.button.y)) pressed = b.id;
        } else if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_LEFT) {
          for (const auto& b : buttons)
            if (b.id == pressed && inside(b.box, e.button.x, e.button.y)) clicked(b.id);
          pressed = 0;
        } else if (e.type == SDL_EVENT_KEY_DOWN) {
          if (e.key.key == SDLK_ESCAPE) running = false;
          else if (e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER) clicked(kEngage);
          else if (e.key.key == SDLK_TAB) page = page == kSourcePage ? kEnhancePage : kSourcePage;
          else if (e.key.key == SDLK_F11) SDL_SetWindowFullscreen(window, !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN));
        }
      } while (running && SDL_PollEvent(&e));
    }
    if (dialog_open && dialog.done) {
      dialog_open = false;
      if (!dialog.path.empty()) start_scan(from_utf8(dialog.path));
    }
    if (state == State::Scanning && scan_done) {
      scan.join();
      if (scanned) {
        state = State::Found;
        io.game = scanned;
        io.picked = scan_path;
        detail = scan_report;
      } else {
        state = State::Failed;
        detail = "Not found in " + to_utf8(scan_path) + ": " + scan_report;
      }
    }
    if (!running) break;

    // ---- the panel
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    // top: corner, bar, title
    p.elbow(fx, 24, 700, 250, cw, 56, 72, 30, kOrange, false);
    p.rect(fx + 712, 24, 70, 56, kLilac);
    p.rect(fx + 794, 24, 24, 56, kPeach);
    const std::string heading = page == kSourcePage ? "GAME SOURCE" : "ENHANCEMENTS";
    const float hw = title.width(heading);
    p.pill(kW - 24 - 44, 24, 44, 56, kOrange, false, true);
    title.draw(renderer, heading, kW - 24 - 44 - 14 - hw, 24 + 28 + title.cap() / 2, kOrange);
    p.rect(fx + 830, 24, std::max(0.0f, kW - 24 - 44 - 26 - hw - (fx + 830)), 56, kTan);
    // left column: the two pages, then blocks with their numbers
    struct Block { float y, h; Colour c; const char* label; };
    const Block blocks[] = {{478, 170, kBlue, "STTNG"}, {660, 44, kTan, "0174"}};
    for (const auto& b : blocks) {
      p.rect(fx, b.y, cw, b.h, b.c);
      small.draw(renderer, b.label, fx + cw - 10 - small.width(b.label), b.y + b.h - 8, kBlack);
    }
    // bottom: corner and bar with the keys
    p.elbow(fx, 716, kW - 48 - 44, 220, cw, 50, 72, 30, kLilac, true);
    p.pill(kW - 24 - 44, 936 - 50, 44, 50, kLilac, false, true);
    const std::string hint = "ENTER  ENGAGE     TAB  NEXT PAGE     F11  FULL SCREEN     ESC  EXIT";
    p.rect(kW - 24 - 52 - small.width(hint) - 28, 886, small.width(hint) + 36, 50, kBlack);
    small.draw(renderer, hint, kW - 24 - 52 - small.width(hint) - 10, 886 + 25 + small.cap() / 2, kLilac);

    // the words
    auto paragraph = [&](const std::string& text, float at, Colour c, int max_lines = 6, float width = 0) {
      int n = 0;
      for (const auto& line : body.wrap(text, width > 0 ? width : content_w)) {
        if (++n > max_lines) break;
        body.draw(renderer, line, content_x, at, c);
        at += 36;
      }
      return at;
    };
    if (page == kSourcePage) {
      big.draw(renderer, "WHERE IS YOUR GAME?", content_x, 146, kOrange);
      paragraph("OpenAFU plays your own copy of Star Trek: The Next Generation - A Final Unity. "
                "Choose the folder where the game is installed (GOG or Steam), your CD drive, or a CD "
                "image (.cue, .iso, .bin, GOG's .gog). Nothing is installed or changed.", 196, kPeach);
      if (!places.empty()) small.draw(renderer, "FOUND ON THIS COMPUTER", content_x, places_top + 22, kLilac);
    } else {
      big.draw(renderer, "HOW SHOULD OPENAFU DRAW?", content_x, 146, kOrange);
      // the introduction; in its place, what the setting pointed at does, or why enhanced cannot be had
      std::string intro =
          "Classic shows every picture as the original drew it. Enhanced lets your graphics card draw it "
          "sharp, with each improvement below on or off. The game and your saves are the same either way.";
      Colour intro_c = kPeach;
      if (!gl_ok) {
        intro = "Enhanced drawing needs OpenGL 3.3, which this computer's graphics card or driver does not offer (" +
                gl_problem + "). Classic is used.";
        intro_c = kRed;
      } else if (io.graphics.enhanced) {
        for (int k = 0; k < toggle_count; ++k)
          if (inside(toggle_box[size_t(k)], mx, my)) {
            intro = std::string(toggles[k].name) + ": " + toggles[k].about;
            intro_c = kOrange;
          }
      }
      paragraph(intro, 196, intro_c, 2);
      for (const auto& [name, at] : group_heads)
        small.draw(renderer, name, content_x, at, io.graphics.enhanced && gl_ok ? kLilac : dimmed(kLilac));
      for (int k = 0; k < toggle_count; ++k) {  // the techniques (dimmed with Classic: they do not apply)
        const SDL_FRect& b = toggle_box[size_t(k)];
        const bool live = gl_ok && io.graphics.enhanced && (!toggles[k].applies || toggles[k].applies());
        const std::string value = toggles[k].value();
        const bool off = value == "OFF";
        Colour c = off ? kLilac : kOrange;
        if (!live) c = dimmed(dimmed(c));
        else if (inside(b, mx, my)) c = lighter(c);
        p.pill(b.x, b.y, b.w, b.h, c);
        body.draw(renderer, toggles[k].name, b.x + 34, b.y + b.h - 13, kBlack);
        body.draw(renderer, value, b.x + b.w - 30 - body.width(value), b.y + b.h - 13, kBlack);
      }
      // a short hint beside EXIT and ENGAGE
      std::string about;
      if (!gl_ok) about = "Classic: every picture as the original drew it.";
      else if (io.graphics.enhanced) about = "Point at a setting to read about it; click it to change it.";
      else about = "Every picture as the original drew it, 640 by 480, enlarged by whole pixels.";
      paragraph(about, about_y, kPeach, 2, 846 - content_x - 24);
    }

    for (const auto& b : buttons) {
      if (b.id >= kToggle) continue;  // (drawn with the ENHANCEMENTS page)
      const bool hover = inside(b.box, mx, my) && !(busy && b.id != kExit);
      Colour c = kOrange;
      std::string label;
      bool left_only = false, column = false;
      if (b.id == kFolder) { c = kOrange; label = "CHOOSE FOLDER"; }
      else if (b.id == kImage) { c = kLilac; label = "CHOOSE CD IMAGE"; }
      else if (b.id == kExit) { c = kRed; label = "EXIT"; }
      else if (b.id == kEngage) { c = state == State::Found ? kOrange : dimmed(kOrange); label = "ENGAGE"; }
      else if (b.id == kPageSource) { c = page == kSourcePage ? kOrange : kLilac; label = "GAME SOURCE"; column = true; }
      else if (b.id == kPageEnhance) { c = page == kEnhancePage ? kOrange : kPeach; label = "ENHANCEMENTS"; column = true; }
      else if (b.id == kClassic) { c = !io.graphics.enhanced ? kOrange : kLilac; label = "CLASSIC"; }
      else if (b.id == kEnhanced) { c = io.graphics.enhanced ? kOrange : kLilac; label = "ENHANCED"; }
      else if (b.id == kDefaults) { c = kTan; label = "DEFAULTS"; }
      else {
        const auto& place = places[size_t(b.id - kPlace)];
        c = kBlue;
        label = place.first + "   " + to_utf8(place.second);
        left_only = true;
      }
      const bool page_button = b.id == kPageSource || b.id == kPageEnhance || b.id == kClassic || b.id == kEnhanced ||
                               b.id == kDefaults;
      if (busy && b.id != kExit && !page_button) c = dimmed(c);
      if (hover && !(b.id == kEngage && state != State::Found)) c = lighter(c);
      const Font& f = (b.id >= kPlace || column) ? small : body;
      if (column) {  // a block of the left column, its name at the bottom right as the numbers
        p.rect(b.box.x, b.box.y, b.box.w, b.box.h, c);
        f.draw(renderer, label, b.box.x + b.box.w - 10 - f.width(label), b.box.y + b.box.h - 8, kBlack);
      } else if (left_only) {
        p.pill(b.box.x, b.box.y, b.box.w, b.box.h, c, true, false);
        std::string shown = label;
        while (f.width(shown) > b.box.w - 60 && shown.size() > 4) shown = shown.substr(0, shown.size() - 4) + "...";
        f.draw(renderer, shown, b.box.x + 34, b.box.y + b.box.h / 2 + f.cap() / 2, kBlack);
      } else {
        p.pill(b.box.x, b.box.y, b.box.w, b.box.h, c);
        f.draw(renderer, label, b.box.x + b.box.w - 30 - f.width(label), b.box.y + b.box.h - 14, kBlack);
      }
    }

    if (page == kSourcePage) {  // status
      const float sy = choose_y + 104;
      p.pill(content_x, sy, 26, 40, kTan, true, false);
      p.rect(content_x + 32, sy, 110, 40, kTan);
      small.draw(renderer, "STATUS", content_x + 32 + 110 - 10 - small.width("STATUS"), sy + 20 + small.cap() / 2, kBlack);
      std::string word;
      Colour wc = kPeach;
      switch (state) {
        case State::Waiting: word = "STANDING BY"; wc = kPeach; break;
        case State::Scanning: word = "SCANNING"; wc = kSky; break;
        case State::Found: word = "GAME FOUND"; wc = kSky; break;
        case State::Failed: word = "NOT FOUND"; wc = kRed; break;
      }
      if (state == State::Scanning) {  // a sweep along the bar while it looks
        const int dots = int((SDL_GetTicks() - t0) / 250 % 4);
        word += std::string(size_t(dots), '.');
      }
      big.draw(renderer, word, content_x + 162, sy + 20 + big.cap() / 2, wc);
      const float bar_x = content_x + 162 + big.width("STANDING BY....") + 20;
      p.rect(bar_x, sy + 14, content_x + content_w - bar_x, 12, state == State::Scanning ? dimmed(kSky) : kGrey);
      if (state == State::Scanning) {
        const float span = content_x + content_w - bar_x - 120;
        const float at = std::fmod(float(SDL_GetTicks() - t0) / 1600.0f, 1.0f) * span;
        p.rect(bar_x + at, sy + 14, 120, 12, kSky);
      }
      std::string shown_detail = detail;
      if (state == State::Waiting) shown_detail = "Choose a folder, a CD drive or a CD image.";
      if (state == State::Found) shown_detail = "Found: " + detail + ". Press ENGAGE to begin.";
      paragraph(shown_detail, sy + 82, state == State::Failed ? kRed : kPeach, 3);
    }
    if (shot_ms >= 0 && SDL_GetTicks() - t0 >= Uint64(shot_ms)) {
      if (SDL_Surface* s = SDL_RenderReadPixels(renderer, nullptr)) { SDL_SaveBMP(s, shot_file.c_str()); SDL_DestroySurface(s); }
      running = false;
      result = SDL_getenv("AFU_PICKERGO") != nullptr && state == State::Found;  // tests: go on into the game
    }
    SDL_RenderPresent(renderer);
  }
  if (scan.joinable()) scan.join();
  SDL_SetRenderLogicalPresentation(renderer, 640, 480, SDL_LOGICAL_PRESENTATION_LETTERBOX);
  SDL_HideCursor();  // the game draws its own pointer
  return result;
}

}  // namespace afu::platform
