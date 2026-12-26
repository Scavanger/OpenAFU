// SPDX-License-Identifier: GPL-3.0-or-later
// Enhanced tactical combat: original ships replaced, in the picture only, by external models from the
// Enhancements folder (ship.json "replaces"). Stage 5 of docs/agent-notes/enhanced-models-architecture.md.
//  - The game draws exactly as before (logic, timing, hit tests, the classic picture); the capture tags
//    each polygon with the object it belongs to (afu::space::CapturedObject).
//  - GlView::draw_scene leaves out the polygons of replaced objects and calls draw_view, which draws the
//    external models into the combat picture with the original's projection and depth rule (1 / z,
//    GREATER), so they sort correctly against everything the game still draws (other ships, shields,
//    beams, torpedoes, explosions).
//  - A ship whose model is missing or broken keeps its original look (logged once).
#pragma once

#include <array>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "afu/enhance/ship_config.h"
#include "afu/space/gpu_capture.h"
#include "model_renderer.h"

namespace afu::platform {

class TacticalModels {
 public:
  // enhancements_root: the Enhancements folder (beside the program). log: one line per event worth noting.
  void configure(const std::string& enhancements_root, std::function<void(const std::string&)> log);
  // A line for the log: which ships replace which originals.
  std::string summary() const;
  bool any() const { return !library_.by_original.empty(); }

  ~TacticalModels();

  struct Options {
    bool ships = true;     // original ships replaced by their new models
    bool stars = false;    // the generated sky (stars, the galaxy's band, faint clouds) behind combat's 3D
    bool glow = true;      // (ships) the models' engines, windows and lights glow
    bool shadows = true;   // (ships) the models shadow themselves
    float emission = 1;
    int texture_cap = 0;   // largest texture side (0: as made)
    float lod_bias = 1;
    int samples = 4;
    // (set by GlView) where the 640 x 480 picture lies in the target: clip x' = f0 x + f2 w, y' = f1 y + f3 w
    float frame[4] = {1, 1, 0, 0};
  };
  // Starts reading the ships' models on a thread of its own (the slow part: decoding their pictures), so
  // they are ready when a battle begins. Any thread; once.
  void start_preload(int texture_cap);
  // The story's towed ship: while on, the Garidian warbird is drawn holding the scout in its tractor beam, as on
  // the bridge's viewer. A picture only: the game knows nothing of it, and nothing can hit it.
  void tow(bool on) { towing_ = on; }
  // In the OpenGL context: whether load_now() has work (models or the sky not ready yet).
  bool needs_loading(const Options& o) const;
  // In the OpenGL context: finishes the reading (waits for the thread), puts the models and the sky on the
  // graphics card. Called when a battle begins, under a loading picture.
  void load_now(const Options& o);
  // In the OpenGL context: which captured objects are replaced (models loaded on first sight if not yet).
  void prepare(const space::CapturedFrame& f, const Options& o, std::vector<char>& replaced);
  // Draws the replaced objects of one view into the bound framebuffer (w x h pixels showing the 640 x 480
  // screen; offx, offy: the measured sub-pixel offset of the original's spans).
  void draw_view(const space::CapturedFrame& f, int view, const std::vector<char>& replaced, int w, int h, float offx,
                 float offy, const Options& o);
  // The generated sky: whether it is drawn (made on first use), and one view's sky into the bound
  // framebuffer (whole w x h viewport; the caller's scissor box keeps it to the view).
  bool sky(const Options& o);
  void draw_sky(const space::CapturedFrame& f, int view, int w, int h, float offx, float offy, const Options& o);
  // A replaced object's attachment points of one kind ("Phaser", "Torpedo", ...) in view space, from its
  // model's AP_<Kind>_* empties placed as the model is drawn (none when it is not replaced or has none).
  std::vector<std::array<float, 3>> attachment_points(const space::CapturedObject& obj, const std::string& kind) const;
  // Whether the combat picture needs the models' glow picture; the glow added (rects: the views, from below).
  bool glow_wanted(const Options& o) const { return o.ships && o.glow && any(); }
  void add_glow(unsigned glow_texture, int w, int h, unsigned target_fbo, const std::vector<std::array<int, 4>>& rects,
                const Options& o);

 private:
  struct Loaded {
    int handle = -1;       // into the renderer (-1: failed)
    const enhance::ShipConfig* config = nullptr;
    enhance::Mat4 fit;     // glTF model space -> the original model's space (game axes)
    bool fitted = false;   // (worked out on first sight: needs the original's size)
  };
  bool ensure_renderer();
  bool tow_wanted() const;
  void load_towed(const Options& o);
  Loaded* upload_for(const std::string& original, const Options& opt);
  Loaded* model_for(const std::string& original, const space::CapturedObject& o, const Options& opt);
  void wait_preload();
  ModelRenderer::SkySettings sky_settings() const;

  // the reading thread: the decoded models by file, for the texture size they were read with
  std::thread preload_;
  std::mutex preload_mutex_;
  std::map<std::string, std::unique_ptr<enhance::ModelAsset>> preloaded_;
  std::map<std::string, std::string> preload_errors_;
  int preload_cap_ = -1;

  enhance::EnhancementLibrary library_;
  std::function<void(const std::string&)> log_;
  std::unique_ptr<ModelRenderer> renderer_;
  bool renderer_failed_ = false;
  std::map<std::string, Loaded> loaded_;   // original model file -> its replacement
  int texture_cap_ = -1;
  bool towing_ = false;
  int towed_ = -1, towed_cap_ = -2;        // the scout's model in the renderer, and the texture size it was read for
  double start_ms_ = -1;
};

}  // namespace afu::platform
