// SPDX-License-Identifier: GPL-3.0-or-later
// Enhanced drawing of space combat (docs/agent-notes/3d-rendering-plan.md, stage 2): what the 3D library
// draws in a frame, recorded for the graphics card while the classic drawing goes on unchanged (so the
// game's logic, timing and depth buffer stay exactly the original's).
//  - Each polygon as the emitter gives it, before clipping: its corners in view space (list B) with their
//    fog, light and texture coordinates (list A), and the span filler the classic drawing chose for it.
//  - The pixels the fillers wrote: which ones still hold a filler's value at the flush, and what was
//    there before the first filler touched them, so the graphics card can draw the 3D between what lies
//    under it and what the game drew over it.
// Not active unless the platform sets GpuCapture::active (enhanced drawing): then the hooks cost a pointer test.
#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace afu::space {

class Mem;

struct CapturedCorner {
  float x = 0, y = 0, z = 0;          // view space
  std::int32_t fog = 0, light = 0;    // 0..0x10000 and 0..0x20000 (rows: (v + 0x800) >> 12)
  std::int32_t u = 0, v = 0;          // texel position, 16.16
  // the direction the light was worked out for (emit.cpp: the corner's or the face's normal)
  float nx = 0, ny = 0, nz = 0;
  bool has_normal = false;
};

// The lights a corner's light was worked out with (emit.cpp light_level: 0x23707c count, 0x237088
// ambient, directions at 0x236f64 + 0x1c i + 0x10): ambient + the sum of the positive dot products,
// at most 2 (as 16.16, 0x10000 with no lights).
struct CapturedLights {
  float ambient = 0;
  std::int32_t count = 0;
  float direction[10][3] = {};
};

// One 3D view (0xbcd34 starts each): the projection sx = x * kx / z + cx (rounded), the view's place on
// the screen and its clip bounds in view pixels.
struct CapturedView {
  double kx = 0, ky = 0;
  double depth_scale = 1048575;         // the original's depth value: trunc(depth_scale / z), at most 0xfffff
  std::int32_t cx = 0, cy = 0;
  std::int32_t ox = 0, oy = 0;          // the view's top left on the 640 x 480 screen
  std::int32_t x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  // the camera's turn (0x211e94, row vectors: a world direction d is d · camera in view space), for
  // drawing what lies at infinity (enhanced stars); read when the view begins and again with each object
  float camera[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
  float camera_at[3] = {};             // the camera's place in the world (0x211f2c)
};

struct CapturedPolygon {
  std::int32_t first = 0, count = 0;   // corners
  std::int32_t view = 0;
  std::int32_t texture = -1;           // into textures, when the filler reads a texture
  std::uint8_t colour = 0;             // palette index of the one colour (no texture): 0x23db84[15-bit colour]
  std::int32_t translucency = 0;       // as the draw call: >= 0x100 translucent, alpha (64 - (t >> 8)) / 64
  // the span filler the classic drawing chose (0xbde24 / 0xbe0ac tables)
  std::uint8_t kind = 0;
  bool chosen = false, depth = true, tex = false, shade = false, fog = false, zero_skip = false, translucent = false;
  bool from_view = true;               // corners from the view positions (else rebuilt from the screen ones)
  std::int32_t lights = -1;            // into lights, when the corners have normals
  std::int32_t object = -1;            // into CapturedFrame::objects: the ship or effect it belongs to
};

// One object the 3D library drew in a view (render3d.cpp render_object): which original model, and where.
// Lets enhanced drawing replace a ship's polygons with an external model (docs/agent-notes/
// enhanced-models-architecture.md, stage 5). Placement in the original's row-vector convention:
// a model point p is at p · rotation + origin in view space (x right, y down, z ahead).
struct CapturedObject {
  std::string model;                   // the model file it was loaded from, lower case ("enterprs.3dv")
  std::uint32_t address = 0;           // the object (the same from frame to frame while it lives)
  std::int32_t view = 0;
  float rotation[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};  // 0x2132cc: the object's rotation × the camera's
  float origin[3] = {};                // 0x236974: the object's origin in view space
  float extent_min[3] = {}, extent_max[3] = {};      // the original model's vertices' bounds (model space)
  std::int32_t polygons = 0;           // polygons drawn for it this frame
  // the lights its corners were lit with, in its own frame (lights_for_object, +0x10 of each light):
  // light = ambient + sum of max(0, dot(direction, normal)), at most 2
  std::int32_t light_count = 0;
  float light_direction[4][3] = {};
  float ambient = 0;
};

struct CapturedTexture {
  std::uint32_t address = 0, pixels_at = 0;
  std::int32_t width = 0, height = 0;
  std::uint64_t hash = 0;              // of size and pixels (the graphics card keeps textures by it)
  std::uint64_t probe = 0;             // of 64 of its pixels (the game reuses texture memory within a frame)
  std::vector<std::uint8_t> pixels;    // palette indices, width x height
};

// A pixel of a star (stars.cpp draw_star): where it is, the colour, what was there before, and how far
// its star's exact position lies from the whole pixel the game drew it at.
struct CapturedStarPixel {
  std::int16_t x = 0, y = 0;
  float dx = 0, dy = 0;
  std::uint8_t colour = 0, before = 0;
};

struct CapturedFrame {
  std::vector<CapturedView> views;
  std::vector<CapturedCorner> corners;
  std::vector<CapturedPolygon> polygons;
  std::vector<CapturedTexture> textures;
  std::vector<std::uint8_t> shade;     // 33 rows x 256 (0x24e384)
  std::vector<std::uint8_t> fog;       // 17 rows x 256 (0x23c784)
  // What the tables were made from (setup.cpp build_shade_table / build_haze_table): light row k gives
  // min(colour * k / 16, light colour), haze row k mixes the colour toward the haze colour by k / 16.
  std::int32_t light_colour[3] = {255, 255, 255};  // 0x237098, 0x237094, 0x237090
  std::uint8_t haze = 0;                           // the haze colour's palette index (0x260490)
  std::vector<CapturedStarPixel> stars;            // in the order drawn (before the 3D)
  std::vector<CapturedLights> lights;
  std::vector<CapturedObject> objects;
  // Per screen pixel (640 x 480): 1 where a filler's value is still there at the flush (the 3D's own
  // pixel); the screen as it was before the 3D (where a filler wrote first: what it found; elsewhere:
  // when the first view began); 1 where something else drew after the 3D began (drawn over it).
  std::vector<std::uint8_t> mine, under, over;
  bool valid = false;                  // usable: every view at full detail, every filler known
};

class GpuCapture {
 public:
  // The capture the combat's 3D reports to (null: enhanced drawing is off). One battle at a time.
  static GpuCapture* active;

  // 0xbcd34: a view begins (its projection and place are read now).
  void view_begins(Mem& m);
  // The emitter, before clipping: the polygon's corners (list A 0x26184c, list B 0x261dc4).
  void corners(Mem& m, std::uint32_t list_a, std::uint32_t list_b, std::int32_t count);
  // The emitter's polygon was clipped away: nothing is drawn.
  void cancel();
  // 0xbcd70 / 0xbceb8: the polygon is drawn (screen corners in `list` when no corners() came first).
  void polygon(Mem& m, std::uint32_t list, std::int32_t count, std::uint32_t colour, std::uint32_t style,
               std::int32_t translucency);
  // 0xbde24 / 0xbe0ac chose a filler for the polygon being drawn (known: false for one not native).
  void filler(bool known, std::uint8_t kind, bool depth, bool tex, bool shade, bool fog, bool zero_skip,
              bool translucent);
  // emit.cpp: corner k of the polygon being emitted had its light worked out for this normal.
  void corner_normal(std::uint32_t k, const float* n) {
    if (k >= kMaxCorners) return;
    normal_[k][0] = n[0], normal_[k][1] = n[1], normal_[k][2] = n[2];
    normal_set_[k] = true;
  }
  // stars.cpp: a star is drawn, exactly at (x, y) on the screen, at whole pixels (sx, sy); its pixels follow.
  void star_begins(float x, float y, std::int32_t sx, std::int32_t sy) {
    in_star_ = true;
    star_dx_ = x - float(sx);
    star_dy_ = y - float(sy);
  }
  void star_ends() { in_star_ = false; }
  bool in_star() const { return in_star_; }
  void star_pixel(std::int32_t x, std::int32_t y, std::uint8_t old, std::uint8_t value) {
    f_.stars.push_back({std::int16_t(x), std::int16_t(y), star_dx_, star_dy_, value, old});
  }
  // A filler writes a pixel.
  void pixel(std::uint32_t address, std::uint8_t old, std::uint8_t value) {
    const std::uint32_t i = address - screen_;
    if (i >= kPixels) return;
    if (stamp_[i] != frame_no_) {
      stamp_[i] = frame_no_;
      first_[i] = old;
    }
    written_[i] = value;
  }
  // render_object (0xbb504), after its matrices: the object's polygons follow until end_object().
  void begin_object(Mem& m, std::uint32_t object);
  void end_object(Mem& m);
  // 0x2769f: the frame is shown. Completes the frame from the back buffer into `out` (false: no 3D this
  // frame) and starts the next.
  bool finish(Mem& m, CapturedFrame& out);

 private:
  static constexpr std::uint32_t kPixels = 640 * 480;
  void start_frame(Mem& m);
  std::uint32_t texture_of(Mem& m, std::uint32_t address);

  CapturedFrame f_;
  std::uint32_t screen_ = 0;           // the back buffer's address
  bool started_ = false;
  bool in_star_ = false;
  static constexpr std::uint32_t kMaxCorners = 64;
  float normal_[kMaxCorners][3] = {};
  bool normal_set_[kMaxCorners] = {};
  std::int32_t pending_lights_ = -1;
  float star_dx_ = 0, star_dy_ = 0;
  std::vector<CapturedCorner> pending_;
  std::vector<std::uint8_t> start_, first_, written_;
  std::vector<std::uint32_t> stamp_;
  std::uint32_t frame_no_ = 0;
  std::int32_t object_ = -1;           // the object being drawn (into f_.objects)
  struct ModelInfo {
    std::string name;
    float min[3] = {}, max[3] = {};
  };
  std::unordered_map<std::uint32_t, ModelInfo> models_;  // model address -> its file and bounds
  const ModelInfo* model_info(Mem& m, std::uint32_t model);
};

}  // namespace afu::space
