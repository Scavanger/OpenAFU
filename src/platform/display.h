// SPDX-License-Identifier: GPL-3.0-or-later
// The game's window and how its pictures reach it (docs/agent-notes/3d-rendering-plan.md, stage 1).
//  - Classic: SDL's renderer shows the game's 640 x 480 picture enlarged by whole pixels, as it always has.
//  - Enhanced: OpenGL 3.3 (GlView) shows the same picture; the graphics-card 3D of the later stages is
//    drawn into it at the window's full resolution. Without OpenGL 3.3 the display falls back to classic.
// Enhanced drawing changes pictures only: never the game's logic, timing or saves.
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace afu::platform {

class GlView;

// The drawing settings (openafu.ini; chosen in the launcher's ENHANCEMENTS page).
struct GraphicsSettings {
  bool enhanced = true;  // graphics=enhanced | classic

  // Reads the setting lines it knows (others are left alone); true if the line was one of them.
  bool read_line(const std::string& line);
  // The lines to write to openafu.ini.
  std::vector<std::string> lines() const;
  // Whether a line of openafu.ini is one of these settings (replaced when the settings are written).
  static bool is_setting(const std::string& line);
};

class Display {
 public:
  Display();
  ~Display();

  // Makes the window (once) and an SDL renderer for the launcher. OpenGL 3.3 is tried out first;
  // gl_available() says whether enhanced drawing is possible on this computer.
  bool open(const std::string& title);
  SDL_Window* window() const { return window_; }
  // The SDL renderer the launcher draws with (valid until start()).
  SDL_Renderer* launcher_renderer() const { return renderer_; }
  bool gl_available() const { return gl_ok_; }
  const std::string& gl_problem() const { return gl_problem_; }

  // After the launcher: sets up the game's drawing. Enhanced falls back to classic when OpenGL fails.
  void start(bool enhanced);
  bool started() const { return started_; }
  bool enhanced() const { return gl_ != nullptr; }
  // For the log: which drawing is in use, and why classic if enhanced was asked for.
  const std::string& description() const { return description_; }

  // Shows a whole picture (0x00RRGGBB, width x height), filling the 4:3 screen: the game's 640 x 480 or
  // a film's 320 x 200.
  void present(const std::uint32_t* rgb, int width, int height);
  // The last picture as the window shows it (tests' film pictures); null if there is none.
  SDL_Surface* read_pixels();
  // Window coordinates (as in mouse events) to the game's 640 x 480 screen, and the same for an event.
  void to_game(float wx, float wy, float& gx, float& gy) const;
  void convert_event(SDL_Event& e) const;
  void set_vsync(bool on);
  void close();

  // Tests (AFU_GLCHECK): each enhanced picture is also drawn at its own size off screen and compared
  // with the classic picture; `report` gets a line every 600 pictures and at close.
  void set_check(std::function<void(const std::string&)> report);

 private:
  SDL_Texture* texture_for(int width, int height);
  void check(const std::uint32_t* rgb, int width, int height);
  void report_check();

  SDL_Window* window_ = nullptr;
  SDL_Renderer* renderer_ = nullptr;
  std::map<std::pair<int, int>, SDL_Texture*> textures_;
  std::unique_ptr<GlView> gl_;
  bool gl_window_ = false, gl_ok_ = false, started_ = false;
  std::string gl_problem_, description_;
  std::vector<std::uint32_t> last_;
  int last_w_ = 0, last_h_ = 0;
  std::function<void(const std::string&)> check_report_;
  long checked_ = 0, check_bad_frames_ = 0, check_bad_pixels_ = 0;
};

}  // namespace afu::platform
