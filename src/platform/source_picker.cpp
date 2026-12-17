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

#include "lcars.h"

namespace afu::platform {

namespace fs = std::filesystem;
using namespace lcars;

namespace {

constexpr float kW = 1280, kH = 960;

fs::path from_utf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }
std::string to_utf8(const fs::path& p) { auto u = p.u8string(); return std::string(u.begin(), u.end()); }

std::string lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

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
         kSection = 50, kToggle = 100 };
  // The techniques of enhanced drawing, as buttons that change at a click (grouped as in the plan).
  GraphicsSettings& gs = io.graphics;
  const std::vector<lcars::Toggle> toggles = lcars::enhancement_toggles(gs);
  const int toggle_count = int(toggles.size());
  // the sections of the ENHANCEMENTS page (GRAPHICS and GAMEPLAY), each with its switches: three
  // columns, a heading above each group, the explanation below
  const std::vector<std::string> sections = lcars::toggle_sections(toggles);
  struct SectionLayout {
    std::vector<SDL_FRect> boxes;
    std::vector<std::pair<std::string, float>> heads;
    float about_y = 0;
  };
  std::vector<SectionLayout> layouts(sections.size());
  for (std::size_t i = 0; i < sections.size(); ++i)
    layouts[i].about_y =
        lcars::lay_out_toggles(toggles, sections[i], content_x, 322, content_w, 3, 38, layouts[i].boxes, layouts[i].heads) + 34;
  std::size_t section = 0;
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
    for (std::size_t i = 0; i < sections.size(); ++i)  // the sections, below ENHANCEMENTS
      buttons.push_back({{fx, 478 + 52.0f * float(i), cw, 44}, kSection + int(i)});
    const std::vector<SDL_FRect>& toggle_box = layouts[section].boxes;
    const bool graphics = sections[section] == lcars::kGraphics;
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
      if (graphics) {
        buttons.push_back({{content_x, 262, 300, 48}, kClassic});
        if (gl_ok) buttons.push_back({{content_x + 320, 262, 300, 48}, kEnhanced});
      }
      buttons.push_back({{content_x + 640, 262, 220, 48}, kDefaults});
      if (gl_ok && io.graphics.enhanced)
        for (int k = 0; k < toggle_count; ++k)
          if (toggle_box[size_t(k)].w > 0) buttons.push_back({toggle_box[size_t(k)], kToggle + k});
    }
    buttons.push_back({{846, 826, 180, 52}, kExit});
    buttons.push_back({{1046, 826, 210, 52}, kEngage});
    const bool busy = state == State::Scanning || dialog_open;
    auto clicked = [&](int id) {
      if (id == kExit) { running = false; return; }
      if (id == kPageSource) { page = kSourcePage; return; }
      if (id == kPageEnhance) { page = kEnhancePage; return; }
      if (id >= kSection && id < kSection + int(sections.size())) {
        page = kEnhancePage;
        section = std::size_t(id - kSection);
        return;
      }
      if (id == kClassic) { io.graphics.enhanced = false; return; }
      if (id == kEnhanced) { io.graphics.enhanced = gl_ok; return; }
      if (id == kDefaults) {  // every technique back to its default (classic or enhanced stays as chosen)
        const bool enhanced = io.graphics.enhanced;
        io.graphics = GraphicsSettings{};
        io.graphics.enhanced = enhanced && gl_ok;
        return;
      }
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
          else if (e.key.key == SDLK_TAB) {  // GAME SOURCE, then each section of ENHANCEMENTS
            if (page == kSourcePage) {
              page = kEnhancePage;
              section = 0;
            } else if (++section >= sections.size()) {
              page = kSourcePage;
              section = 0;
            }
          }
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
    const float sections_end = 478 + 52.0f * float(sections.size());
    const Block blocks[] = {{sections_end, 648 - sections_end, kBlue, "STTNG"}, {660, 44, kTan, "0174"}};
    for (const auto& b : blocks) {
      if (b.h < 30) continue;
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
      big.draw(renderer, lcars::section_heading(sections[section]), content_x, 146, kOrange);
      // the introduction; in its place, what the setting pointed at does, or why enhanced cannot be had
      std::string intro =
          "Classic shows every picture as the original drew it. Enhanced lets your graphics card draw it "
          "sharp, with each improvement below on or off. Classic uses the original nine save slots.";
      Colour intro_c = kPeach;
      if (!graphics) {
        intro = "Gameplay improvements apply in Enhanced mode. Point at a setting for details.";
        for (int k = 0; k < toggle_count; ++k)
          if (inside(toggle_box[size_t(k)], mx, my)) {
            intro = std::string(toggles[k].name) + ": " + toggles[k].about;
            intro_c = kOrange;
          }
      } else if (!gl_ok) {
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
      const bool section_live = io.graphics.enhanced && gl_ok;
      for (const auto& [name, at] : layouts[section].heads)
        small.draw(renderer, name, content_x, at, section_live ? kLilac : dimmed(kLilac));
      for (int k = 0; k < toggle_count; ++k) {  // the switches (GRAPHICS' dimmed with Classic: they do not apply)
        const SDL_FRect& b = toggle_box[size_t(k)];
        if (b.w <= 0) continue;
        const bool live = section_live && (!toggles[k].applies || toggles[k].applies());
        const std::string value = toggles[k].value();
        const bool off = value == "OFF";
        Colour c = off ? kLilac : kOrange;
        if (!live) c = dimmed(dimmed(c));
        else if (inside(b, mx, my)) c = lighter(c);
        p.pill(b.x, b.y, b.w, b.h, c);
        body.draw(renderer, toggles[k].name, b.x + 34, middle(body, b.y, b.h), kBlack);
        body.draw(renderer, value, b.x + b.w - 30 - body.width(value), middle(body, b.y, b.h), kBlack);
      }
      // a short hint beside EXIT and ENGAGE
      std::string about;
      if (section_live) about = "Point at a setting for details. Click it to change it.";
      else if (!graphics) about = "Choose Enhanced under Graphics to enable these options.";
      else if (!gl_ok) about = "Classic: every picture as the original drew it.";
      else about = "Every picture as the original drew it, 640 by 480, enlarged by whole pixels.";
      paragraph(about, layouts[section].about_y, kPeach, 2, 846 - content_x - 24);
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
      else if (b.id >= kSection && b.id < kSection + int(sections.size())) {
        const bool on = page == kEnhancePage && section == std::size_t(b.id - kSection);
        c = on ? kOrange : kTan;
        label = sections[std::size_t(b.id - kSection)];
        column = true;
      } else {
        const auto& place = places[size_t(b.id - kPlace)];
        c = kBlue;
        label = place.first + "   " + to_utf8(place.second);
        left_only = true;
      }
      const bool page_button = b.id == kPageSource || b.id == kPageEnhance || b.id == kClassic || b.id == kEnhanced ||
                               b.id == kDefaults || (b.id >= kSection && b.id < kToggle);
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
        f.draw(renderer, shown, b.box.x + 34, middle(f, b.box.y, b.box.h), kBlack);
      } else {
        p.pill(b.box.x, b.box.y, b.box.w, b.box.h, c);
        f.draw(renderer, label, b.box.x + b.box.w - 30 - f.width(label), middle(f, b.box.y, b.box.h), kBlack);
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
