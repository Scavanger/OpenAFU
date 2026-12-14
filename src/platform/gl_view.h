// SPDX-License-Identifier: GPL-3.0-or-later
// The window's picture drawn with OpenGL 3.3: the game's screen as it is, and the space combat's
// 3D (afu::dos::GpuFrame) drawn by the graphics card at the window's full resolution, with a depth
// buffer, anti-aliased edges and the game's own textures, lighting table and palette (the shader
// does the same table lookups as the original span fillers).
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "afu/dos/scene3d.h"
#include "afu/space/gpu_capture.h"

namespace afu::platform {

// How the native combat's 3D (afu::space::CapturedFrame) is drawn.
struct SceneOptions {
  bool snap = false;         // corners on whole game pixels as the original rounds them (else exact)
  bool perspective = false;  // texture, light and fog interpolated with perspective (else across the screen, as the original)
  int samples = 4;           // anti-aliasing samples per pixel (1: none)
  bool full_resolution = true;  // at the window's resolution (else at 640 x 480, enlarged)
};

class GlView {
 public:
  // Makes an OpenGL context for the window (created with SDL_WINDOW_OPENGL). False, with a
  // reason in error(), when the graphics driver cannot (the caller then uses SDL's renderer).
  bool init(SDL_Window* window);
  ~GlView();
  const std::string& error() const { return error_; }
  // The driver's OpenGL version text (after init).
  const unsigned char* version() const;

  // Draws one picture and shows it. rgb: the game's screen (0xAARRGGBB, width x height, stretched
  // to 4:3); frame: the 3D to draw over it, or null; palette: the game's colours.
  void present(const uint32_t* rgb, int width, int height, const dos::GpuFrame* frame, const uint32_t palette[256]);
  // The same picture into an image of out_w x out_h pixels (for tests).
  bool capture(const uint32_t* rgb, int width, int height, const dos::GpuFrame* frame, const uint32_t palette[256],
               int out_w, int out_h, std::vector<uint32_t>& out);

  // Space combat with its 3D drawn by the graphics card: rgb is the game's classic picture (640 x 480,
  // with the pointer), scene what lay under the 3D, the 3D itself and what was drawn over it.
  void present_scene(const uint32_t* rgb, const space::CapturedFrame& scene, const uint32_t palette[256],
                     const SceneOptions& options);
  // The same into an image of out_w x out_h pixels (for tests).
  bool capture_scene(const uint32_t* rgb, const space::CapturedFrame& scene, const uint32_t palette[256],
                     const SceneOptions& options, int out_w, int out_h, std::vector<uint32_t>& out);

  // Window coordinates (as in mouse events) to the game's 640 x 480 screen.
  void to_game(float wx, float wy, float& gx, float& gy) const;

 private:
  void draw(const uint32_t* rgb, int width, int height, const dos::GpuFrame* frame, const uint32_t palette[256],
            int vx, int vy, int vw, int vh, int total_w, int total_h);
  bool place(uint64_t key, int width, int height, const uint8_t* pixels, int& x, int& y);
  void draw_scene(const uint32_t* rgb, const space::CapturedFrame& scene, const uint32_t palette[256],
                  const SceneOptions& options, int w, int h);
  // The off-screen picture the scene is drawn into (made again when its size or samples change).
  bool target(int w, int h, int samples);

  SDL_Window* window_ = nullptr;
  SDL_GLContext context_ = nullptr;
  std::string error_;
  unsigned screen_prog_ = 0, scene_prog_ = 0;
  unsigned screen_tex_ = 0, atlas_ = 0, shade_tex_ = 0, palette_tex_ = 0, hidden_tex_ = 0;
  unsigned vao_ = 0, vbo_ = 0, quad_vao_ = 0;
  int screen_w_ = 0, screen_h_ = 0;
  // Texture atlas (palette indices): shelves of textures, emptied when full.
  static constexpr int kAtlas = 2048;
  std::map<uint64_t, std::pair<int, int>> placed_;
  int shelf_x_ = 0, shelf_y_ = 0, shelf_h_ = 0;
  struct GlVertex {
    float x, y, depth, light, u, v;
    float ax, ay, aw, ah;  // the texture's place in the atlas
    float alpha;
    int32_t mode, colour;
  };
  std::vector<GlVertex> vertices_;

  // The native combat's 3D.
  unsigned scene3_prog_[2] = {}, over_prog_ = 0;  // [0] across the screen, [1] with perspective
  unsigned fog_tex_ = 0, under_tex_ = 0, over_tex_ = 0;
  unsigned scene3_vao_ = 0, scene3_vbo_ = 0;
  unsigned target_fb_ = 0, target_rb_[2] = {}, resolve_fb_ = 0, resolve_rb_ = 0;
  int target_w_ = 0, target_h_ = 0, target_samples_ = 0;
  struct SceneVertex {
    float px, py, pz, pw;          // clip space
    float u, v, light, fog;        // texel, light row and fog row (whole numbers at the corners)
    float ax, ay, aw, ah;          // the texture's place in the atlas
    float alpha;
    float inv_z;                   // 1 / z (the depth)
    int32_t flags, colour;         // 1 texture, 2 light, 4 fog, 8 texel 0 see-through; the one colour
  };
  struct SceneRun {
    int first, count, view;
    bool depth, blend;
  };
  std::vector<SceneVertex> scene_vertices_;
  std::vector<SceneRun> runs_;
  std::vector<uint32_t> under_rgb_, over_rgb_;
};

}  // namespace afu::platform
