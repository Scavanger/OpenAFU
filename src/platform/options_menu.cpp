// SPDX-License-Identifier: GPL-3.0-or-later
// Enhanced drawing's F1 menu in combat; see options_menu.h. Drawn with SDL's software renderer into a
// picture of its own, in the launcher's manner (lcars.h).
#include "options_menu.h"

#include <cstring>

#include "afu/ui_text.h"
#include "lcars.h"

namespace afu::platform {

using namespace lcars;
using afu::language::chop_utf8;
using afu::language::ui;

namespace {

constexpr float kW = 1280;
constexpr float fx = 24, cw = 176, content_x = 236, content_w = 1004;
enum {
  kPageBattle = 1, kPageControls, kDefaults, kResume,
  kDetail = 10, kStars, kRadar, kHalfSize,
  kPageSection = 30,  // + the section
  kRow = 100,      // + the key row
  kToggle = 200,   // + the drawing switch
};

const char* const kDetailName[3] = {"HIGH", "MEDIUM", "LOW"};
const char* const kDetailLines[3] = {"GOURAUD SHADING ON, TEXTURE MAPPING ON", "GOURAUD SHADING ON, TEXTURE MAPPING OFF",
                                     "GOURAUD SHADING OFF, TEXTURE MAPPING OFF"};

// The name of a key or an action, from the game's program.
std::string upper(const std::string& s) { return afu::language::upper_utf8(afu::language::ui_battle(s)); }

bool inside(const SDL_FRect& b, float x, float y) { return x >= b.x && y >= b.y && x < b.x + b.w && y < b.y + b.h; }

struct Button {
  SDL_FRect box;
  int id;
};

}  // namespace

struct OptionsMenu::Impl {
  SDL_Surface* surface = nullptr;
  SDL_Renderer* renderer = nullptr;
  Font title, big, body, small;
  bool fonts = false;
  std::vector<Toggle> toggles;
  std::vector<std::string> sections;
  struct Layout {
    std::vector<SDL_FRect> boxes;
    std::vector<std::pair<std::string, float>> heads;
  };
  std::vector<Layout> layouts;  // per section
  std::vector<Button> buttons;
  int blink = -1;  // the waiting row's blink when last drawn
  ~Impl() {
    if (renderer) SDL_DestroyRenderer(renderer);
    if (surface) SDL_DestroySurface(surface);
  }
};

OptionsMenu::OptionsMenu(GraphicsSettings& graphics, const std::vector<afu::enhance::VideoPack>& videos, std::uint8_t (*scan_code)(SDL_Scancode))
    : impl_(std::make_unique<Impl>()), graphics_(graphics), scan_code_(scan_code) {
  impl_->toggles = enhancement_toggles(graphics_, videos);
  impl_->sections = toggle_sections(impl_->toggles);
  impl_->layouts.resize(impl_->sections.size());
  for (std::size_t i = 0; i < impl_->sections.size(); ++i)
    lay_out_toggles(impl_->toggles, impl_->sections[i], content_x, 284, content_w, 3, 32, impl_->layouts[i].boxes,
                    impl_->layouts[i].heads);
}

OptionsMenu::~OptionsMenu() = default;

void OptionsMenu::show(const afu::space::CombatOptionsInfo& info, const afu::space::CombatSettings& settings) {
  if (!open_) {  // newly opened
    page_ = Page::Section;
    section_ = 0;
    waiting_row_ = -1;
    message_.clear();
    pressed_ = 0;
    opened_ms_ = SDL_GetTicks();
  }
  info_ = info;
  settings_ = applied_ = settings;
  open_ = true;
  dirty_ = true;
}

void OptionsMenu::click(int id) {
  dirty_ = true;
  if (id == kResume) {
    open_ = false;
    waiting_row_ = -1;
    return;
  }
  const bool section_tab = id >= kPageSection && id < kPageSection + int(impl_->sections.size());
  if (section_tab) {
    page_ = Page::Section;
    section_ = std::size_t(id - kPageSection);
  } else if (id == kPageBattle) page_ = Page::Battle;
  else if (id == kPageControls) page_ = Page::Controls;
  if (section_tab || id == kPageBattle || id == kPageControls) {
    waiting_row_ = -1;
    message_.clear();
    return;
  }
  if (id == kDefaults) {
    if (page_ == Page::Section) {  // every enhancement back to its default (enhanced drawing stays)
      graphics_.reset_enhancements();
      graphics_changed_ = true;
    } else {  // as the original's DEFAULT (0x9980f)
      settings_.detail = 0;
      settings_.stars = true;
      settings_.radar = true;
      settings_.half_size = false;
      settings_.keys = info_.default_keys;
      waiting_row_ = -1;
      message_.clear();
    }
    return;
  }
  if (id == kDetail) settings_.detail = (settings_.detail + 1) % 3;
  else if (id == kStars) settings_.stars = !settings_.stars;
  else if (id == kRadar) settings_.radar = !settings_.radar;
  else if (id == kHalfSize) settings_.half_size = !settings_.half_size;
  else if (id >= kRow && id < kRow + 16) {
    waiting_row_ = waiting_row_ == id - kRow ? -1 : id - kRow;
    message_.clear();
  } else if (id >= kToggle && id < kToggle + int(impl_->toggles.size())) {
    impl_->toggles[std::size_t(id - kToggle)].next();
    graphics_changed_ = true;
  }
}

void OptionsMenu::key(const SDL_KeyboardEvent& k) {
  dirty_ = true;
  const std::uint32_t code = std::uint32_t(scan_code_(k.scancode)) << 8;
  if (waiting_row_ >= 0) {  // the key for the row
    if (k.scancode == SDL_SCANCODE_ESCAPE) {
      waiting_row_ = -1;
      message_.clear();
      return;
    }
    if (code == 0x3b00) {
      message_ = ui("F1 CANNOT BE GIVEN: IT OPENS THIS MENU.");
      return;
    }
    if (code == 0) return;  // (a key the game does not know: Shift, Ctrl, ...)
    std::string name;
    for (const auto& [c, n] : info_.keys)
      if (c == code) {
        name = upper(n);
        break;
      }
    if (name.empty()) {
      message_ = ui("THAT KEY CANNOT BE GIVEN.");
      return;
    }
    for (int r = 0; r < 16; ++r)
      if (r != waiting_row_ && settings_.keys[std::size_t(r)] == code) {
        message_ = ui("{key} IS ALREADY GIVEN TO {action}.", {{"{key}", name}, {"{action}", upper(info_.actions[std::size_t(r)])}});
        return;
      }
    settings_.keys[std::size_t(waiting_row_)] = code;
    message_.clear();
    waiting_row_ = -1;
    return;
  }
  if (k.scancode == SDL_SCANCODE_ESCAPE || k.scancode == SDL_SCANCODE_F1) click(kResume);
  else if (k.scancode == SDL_SCANCODE_TAB)
    click(page_ == Page::Section ? (section_ + 1 < impl_->sections.size() ? kPageSection + int(section_) + 1 : kPageBattle)
          : page_ == Page::Battle ? kPageControls : kPageSection);
}

void OptionsMenu::event(const SDL_Event& e) {
  if (!open_) return;
  switch (e.type) {
    case SDL_EVENT_MOUSE_MOTION:
      mx_ = e.motion.x * 2;
      my_ = e.motion.y * 2;
      dirty_ = true;
      break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
      if (e.button.button != SDL_BUTTON_LEFT) break;
      mx_ = e.button.x * 2;
      my_ = e.button.y * 2;
      pressed_ = 0;
      for (const auto& b : impl_->buttons)
        if (inside(b.box, mx_, my_)) pressed_ = b.id;
      dirty_ = true;
      break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
      if (e.button.button != SDL_BUTTON_LEFT) break;
      mx_ = e.button.x * 2;
      my_ = e.button.y * 2;
      for (const auto& b : impl_->buttons)
        if (b.id == pressed_ && inside(b.box, mx_, my_)) {
          click(b.id);
          break;
        }
      pressed_ = 0;
      break;
    case SDL_EVENT_KEY_DOWN:
      if (!e.key.repeat) key(e.key);
      break;
    default: break;
  }
}

const std::uint32_t* OptionsMenu::picture() {
  if (!open_) return nullptr;
  if (!impl_->renderer) {
    impl_->surface = SDL_CreateSurface(width(), height(), SDL_PIXELFORMAT_ARGB8888);
    if (impl_->surface) impl_->renderer = SDL_CreateSoftwareRenderer(impl_->surface);
    if (!impl_->renderer) return nullptr;
    impl_->fonts = impl_->title.init(impl_->renderer, 50) && impl_->big.init(impl_->renderer, 40) &&
                   impl_->body.init(impl_->renderer, 27) && impl_->small.init(impl_->renderer, 21);
    if (!impl_->fonts) return nullptr;
  }
  const int blink = waiting_row_ >= 0 ? int((SDL_GetTicks() - opened_ms_) / 400 % 2) : -1;
  if (blink != impl_->blink) dirty_ = true;
  if (dirty_) {
    impl_->blink = blink;
    draw();
    dirty_ = false;
    ++version_;
  }
  return pixels_.data();
}

void OptionsMenu::draw() {
  SDL_Renderer* r = impl_->renderer;
  Painter p(r);
  Font &title = impl_->title, &big = impl_->big, &body = impl_->body, &small = impl_->small;
  auto& buttons = impl_->buttons;
  buttons.clear();
  // the left column's tabs: the sections, BATTLE, CONTROLS (shorter when there are more of them)
  const int tabs = int(impl_->sections.size()) + 2;
  const float tab_h = tabs <= 3 ? 84 : std::max(44.0f, (418 - 12.0f * float(tabs - 1)) / float(tabs));
  auto tab = [&](int k) { return SDL_FRect{fx, 286 + float(k) * (tab_h + 12), cw, tab_h}; };
  for (int k = 0; k < tabs - 2; ++k) buttons.push_back({tab(k), kPageSection + k});
  buttons.push_back({tab(tabs - 2), kPageBattle});
  buttons.push_back({tab(tabs - 1), kPageControls});
  const float tabs_end = 286 + float(tabs) * (tab_h + 12);
  buttons.push_back({{846, 826, 180, 52}, kDefaults});
  buttons.push_back({{1046, 826, 210, 52}, kResume});
  // the page's own buttons
  std::vector<std::pair<SDL_FRect, int>> battle;  // (box, id)
  const std::vector<SDL_FRect>& toggle_box = impl_->layouts[section_].boxes;
  if (page_ == Page::Section) {
    for (std::size_t k = 0; k < impl_->toggles.size(); ++k)
      if (toggle_box[k].w > 0) buttons.push_back({toggle_box[k], kToggle + int(k)});
  } else if (page_ == Page::Battle) {
    for (int k = 0; k < 4; ++k) battle.push_back({{content_x, 330 + 62.0f * float(k), 480, 48}, kDetail + k});
    for (const auto& [box, id] : battle) buttons.push_back({box, id});
  } else {
    const float colw = (content_w - 16) / 2;
    for (int row = 0; row < 16; ++row)
      buttons.push_back({{content_x + float(row / 8) * (colw + 16), 330 + 46.0f * float(row % 8), colw, 40}, kRow + row});
  }

  // see-through around the panel: the battle shows dimly behind it
  SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
  SDL_SetRenderDrawColor(r, 0, 0, 0, 205);
  SDL_RenderClear(r);
  // top: corner, bar, title
  p.elbow(fx, 24, 700, 250, cw, 56, 72, 30, kOrange, false);
  p.rect(fx + 712, 24, 70, 56, kLilac);
  p.rect(fx + 794, 24, 24, 56, kPeach);
  const std::string heading = ui("OPTIONS");
  const float hw = title.width(heading);
  p.pill(kW - 24 - 44, 24, 44, 56, kOrange, false, true);
  title.draw(r, heading, kW - 24 - 44 - 14 - hw, 24 + 28 + title.cap() / 2, kOrange);
  p.rect(fx + 830, 24, std::max(0.0f, kW - 24 - 44 - 26 - hw - (fx + 830)), 56, kTan);
  // left column: the pages, then a block with its number
  if (648 - tabs_end >= 30) {
    p.rect(fx, tabs_end, cw, 648 - tabs_end, kBlue);
    const std::string tactical = ui("TACTICAL");
    small.draw(r, tactical, fx + cw - 10 - small.width(tactical), 648 - 8, kBlack);
  }
  p.rect(fx, 660, cw, 44, kTan);
  small.draw(r, "F1", fx + cw - 10 - small.width("F1"), 660 + 44 - 8, kBlack);
  // bottom: corner and bar with the keys
  p.elbow(fx, 716, kW - 48 - 44, 220, cw, 50, 72, 30, kLilac, true);
  p.pill(kW - 24 - 44, 936 - 50, 44, 50, kLilac, false, true);
  const std::string hint = ui("F1 OR ESC  RESUME     TAB  NEXT PAGE");
  p.rect(kW - 24 - 52 - small.width(hint) - 28, 886, small.width(hint) + 36, 50, kBlack);
  small.draw(r, hint, kW - 24 - 52 - small.width(hint) - 10, 886 + 25 + small.cap() / 2, kLilac);

  auto paragraph = [&](const std::string& text, float at, Colour c, int max_lines = 3, float w = content_w) {
    int n = 0;
    for (const auto& line : body.wrap(text, w)) {
      if (++n > max_lines) break;
      body.draw(r, line, content_x, at, c);
      at += 36;
    }
    return at;
  };
  auto pill_with = [&](const SDL_FRect& b, Colour c, std::string name, std::string value) {
    p.pill(b.x, b.y, b.w, b.h, c);
    while (!value.empty() && small.width(value) > b.w * 0.6f) chop_utf8(value);  // (a video pack's name)
    const Font& f = body.width(name) + body.width(value) + 80 > b.w ? small : body;
    while (!name.empty() && f.width(name) + f.width(value) + 74 > b.w) chop_utf8(name);
    f.draw(r, name, b.x + 34, middle(f, b.y, b.h), kBlack);
    if (!value.empty()) f.draw(r, value, b.x + b.w - 30 - f.width(value), middle(f, b.y, b.h), kBlack);
  };
  const std::string paused = ui("THE BATTLE IS PAUSED");
  small.draw(r, paused, kW - 24 - small.width(paused), 112, kSky);
  const bool on_defaults = inside(SDL_FRect{846, 826, 180, 52}, mx_, my_);
  const std::string defaults_about =
      ui(page_ == Page::Section ? "DEFAULTS: every enhancement on."
                                : "DEFAULTS: the original's settings and keys, as its DEFAULT button gives them.");

  std::string intro;
  Colour intro_c = kPeach;
  if (page_ == Page::Section) {
    const bool graphics = impl_->sections[section_] == kGraphics;
    big.draw(r, ui(section_heading(impl_->sections[section_])), content_x, 146, kOrange);
    intro = ui(graphics ? "Each improvement of enhanced drawing, on or off; a change shows at once and is remembered. "
                       "Classic or enhanced is chosen in the launcher."
                     : "Each enhancement, on or off; a change takes effect at once and is remembered.");
    for (std::size_t k = 0; k < impl_->toggles.size(); ++k)
      if (inside(toggle_box[k], mx_, my_)) {
        intro = ui(impl_->toggles[k].name) + ": " + ui(impl_->toggles[k].about);
        intro_c = kOrange;
      }
    paragraph(on_defaults ? defaults_about : intro, 196, on_defaults ? kOrange : intro_c);
    for (const auto& [name, at] : impl_->layouts[section_].heads) small.draw(r, ui(name), content_x, at, kLilac);
    for (std::size_t k = 0; k < impl_->toggles.size(); ++k) {
      const SDL_FRect& b = toggle_box[k];
      if (b.w <= 0) continue;
      const auto& t = impl_->toggles[k];
      const bool live = !t.applies || t.applies();
      const std::string value = t.value();
      Colour c = value == "OFF" ? kLilac : kOrange;
      if (!live) c = dimmed(dimmed(c));
      else if (inside(b, mx_, my_)) c = lighter(c);
      pill_with(b, c, ui(t.name), ui(value));
    }
  } else if (page_ == Page::Battle) {
    big.draw(r, ui("THE BATTLE'S OWN SETTINGS"), content_x, 146, kOrange);
    intro = ui("The settings of the original's F1 screen that change the picture. A change takes effect at once and "
               "is saved as the original saves it.");
    const char* names[4] = {"RENDERING DETAIL", "STARS", "RADAR", "3D RESOLUTION"};
    const std::string values[4] = {kDetailName[settings_.detail % 3], settings_.stars ? "ON" : "OFF",
                                   settings_.radar ? "ON" : "OFF", settings_.half_size ? "2X" : "1X"};
    const char* about[4] = {
        "The detail of the ships' hulls, as in the original. High: shaded and textured. Medium: shaded, "
        "without textures. Low: flat colours.",
        "The stars behind the battle, shown or not.",
        "The radar marks at the edges of the main view that show where the target is.",
        "1X: the 3D at full size. 2X: the original's faster mode, the 3D drawn at half size and enlarged; "
        "the 3D is then shown as the original drew it, without enhanced drawing."};
    for (int k = 0; k < 4; ++k) {
      const SDL_FRect& b = battle[std::size_t(k)].first;
      const bool off = values[k] == "OFF" || values[k] == "2X";
      Colour c = off ? kLilac : kOrange;
      if (inside(b, mx_, my_)) {
        c = lighter(c);
        intro = ui(names[k]) + ": " + ui(about[k]);
        intro_c = kOrange;
      }
      pill_with(b, c, ui(names[k]), ui(values[k]));
    }
    small.draw(r, ui(kDetailLines[settings_.detail % 3]), content_x + 500, 330 + 24 + small.cap() / 2, kPeach);
    paragraph(on_defaults ? defaults_about : intro, 196, on_defaults ? kOrange : intro_c);
  } else {
    big.draw(r, ui("FLIGHT CONTROLS"), content_x, 146, kOrange);
    intro = waiting_row_ >= 0
                ? ui("Press the key for {action}. Esc: leave it as it is.", {{"{action}", upper(info_.actions[std::size_t(waiting_row_)])}})
                : ui("Click an action, then press its new key. Each key can serve one action; F1 and Esc cannot be "
                     "given.");
    paragraph(on_defaults ? defaults_about : intro, 196, on_defaults ? kOrange : waiting_row_ >= 0 ? kSky : kPeach);
    for (int row = 0; row < 16; ++row) {
      const SDL_FRect* b = nullptr;
      for (const auto& bt : buttons)
        if (bt.id == kRow + row) b = &bt.box;
      if (!b) continue;
      std::string key_name = "?";
      for (const auto& [c, n] : info_.keys)
        if (c == settings_.keys[std::size_t(row)]) {
          key_name = upper(n);
          break;
        }
      Colour c = row % 2 ? kPeach : kOrange;
      if (row == waiting_row_) {
        c = impl_->blink == 1 ? lighter(kSky) : kSky;
        key_name = ui("PRESS A KEY");
      } else if (inside(*b, mx_, my_)) {
        c = lighter(c);
      }
      pill_with(*b, c, upper(info_.actions[std::size_t(row)]), key_name);
    }
    if (!message_.empty()) body.draw(r, message_, content_x, 330 + 46 * 8 + 30, kRed);
  }

  // the pages, DEFAULTS and RESUME
  for (const auto& b : buttons) {
    if ((b.id >= kDetail && b.id <= kHalfSize) || b.id >= kRow) continue;  // (drawn with the page)
    const bool hover = inside(b.box, mx_, my_);
    Colour c = kOrange;
    std::string label;
    bool column = false;
    if (b.id >= kPageSection && b.id < kPageSection + int(impl_->sections.size())) {
      const std::size_t i = std::size_t(b.id - kPageSection);
      c = page_ == Page::Section && section_ == i ? kOrange : i % 2 ? kPeach : kLilac;
      label = impl_->sections[i];
      column = true;
    } else if (b.id == kPageBattle) { c = page_ == Page::Battle ? kOrange : kPeach; label = "BATTLE"; column = true; }
    else if (b.id == kPageControls) { c = page_ == Page::Controls ? kOrange : kLilac; label = "CONTROLS"; column = true; }
    else if (b.id == kDefaults) { c = kTan; label = "DEFAULTS"; }
    else if (b.id == kResume) { c = kOrange; label = "RESUME"; }
    if (hover) c = lighter(c);
    label = ui(label);
    if (column) {
      p.rect(b.box.x, b.box.y, b.box.w, b.box.h, c);
      small.draw(r, label, b.box.x + b.box.w - 10 - small.width(label), b.box.y + b.box.h - 8, kBlack);
    } else {
      p.pill(b.box.x, b.box.y, b.box.w, b.box.h, c);
      body.draw(r, label, b.box.x + (b.box.w - body.width(label)) / 2, middle(body, b.box.y, b.box.h), kBlack);
    }
  }

  SDL_FlushRenderer(r);
  SDL_Surface* s = impl_->surface;
  pixels_.resize(std::size_t(width()) * std::size_t(height()));
  for (int y = 0; y < height(); ++y)
    std::memcpy(&pixels_[std::size_t(y) * std::size_t(width())], static_cast<const std::uint8_t*>(s->pixels) + std::size_t(y) * std::size_t(s->pitch),
                std::size_t(width()) * 4);
}

}  // namespace afu::platform
