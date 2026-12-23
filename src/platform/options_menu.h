// SPDX-License-Identifier: GPL-3.0-or-later
// F1 in combat with enhanced drawing: OpenAFU's own options menu (not in the original), in the launcher's
// style, shown over the paused battle. Its pages:
//  - a page for each section of the launcher's ENHANCEMENTS page, with its switches (openafu.ini):
//    GRAPHICS today; enhancements that are not about drawing will come in sections of their own.
//  - BATTLE: those of the original F1 screen's settings that still change the picture: the rendering
//    detail, stars, radar and the 3D's resolution (savegame\options.dat, as the original writes it).
//  - CONTROLS: the sixteen flight keys, given another key as on the original's screen.
// Every change takes effect at once. The menu draws itself into a picture (1280 x 960, see-through
// around the panel) that the display lays over the battle; combat (on its own thread) applies the
// battle's settings and keys (afu/space/help.h).
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "afu/enhance/video_pack.h"
#include "afu/space/help.h"
#include "display.h"

namespace afu::platform {

class OptionsMenu {
 public:
  // `graphics`: the drawing settings the switches change (the caller shows and saves them when
  // graphics_changed() says so). `scan_code`: SDL's key positions to the PC keyboard's scan codes.
  // `videos`: the video packs to choose from (must outlive the menu).
  OptionsMenu(GraphicsSettings& graphics, const std::vector<afu::enhance::VideoPack>& videos, std::uint8_t (*scan_code)(SDL_Scancode));
  ~OptionsMenu();
  OptionsMenu(const OptionsMenu&) = delete;
  OptionsMenu& operator=(const OptionsMenu&) = delete;

  // Opens the menu (or carries on with it) with combat's settings as they are now.
  void show(const afu::space::CombatOptionsInfo& info, const afu::space::CombatSettings& settings);
  // An input event; the mouse in the game's 640 x 480 coordinates (Display::convert_event).
  void event(const SDL_Event& e);
  bool open() const { return open_; }
  // The battle's settings as the player has made them; changed() until combat has them (show()).
  const afu::space::CombatSettings& settings() const { return settings_; }
  bool changed() const { return !(settings_ == applied_); }
  // True once after a drawing switch changed.
  bool graphics_changed() {
    const bool c = graphics_changed_;
    graphics_changed_ = false;
    return c;
  }
  // The picture (0xAARRGGBB, width() x height()), drawn again if anything changed; null when closed.
  const std::uint32_t* picture();
  // Counts the pictures drawn (a new one only when something changed).
  std::uint64_t version() const { return version_; }
  static constexpr int width() { return 1280; }
  static constexpr int height() { return 960; }

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
  GraphicsSettings& graphics_;
  std::uint8_t (*scan_code_)(SDL_Scancode);
  afu::space::CombatOptionsInfo info_;
  afu::space::CombatSettings settings_, applied_;
  bool open_ = false, graphics_changed_ = false, dirty_ = true;
  // the pages: each section of the enhancements (GRAPHICS, later others: lcars::Toggle), then the
  // battle's own settings and the controls
  enum class Page { Section, Battle, Controls } page_ = Page::Section;
  std::size_t section_ = 0;
  float mx_ = -1, my_ = -1;  // the pointer, in the menu's 1280 x 960
  int pressed_ = 0;
  int waiting_row_ = -1;  // the key row waiting for a key
  std::string message_;   // a word on the last key (a key that cannot be given)
  std::uint64_t opened_ms_ = 0;
  std::vector<std::uint32_t> pixels_;
  std::uint64_t version_ = 0;
  void click(int id);
  void key(const SDL_KeyboardEvent& k);
  void draw();
};

}  // namespace afu::platform
