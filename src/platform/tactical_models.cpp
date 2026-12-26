// SPDX-License-Identifier: GPL-3.0-or-later
#include "tactical_models.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <set>

namespace afu::platform {

using enhance::Mat4;
using enhance::Quat;
using enhance::Vec3;

TacticalModels::~TacticalModels() {
  if (preload_.joinable()) preload_.join();
}

void TacticalModels::configure(const std::string& root, std::function<void(const std::string&)> log) {
  log_ = std::move(log);
  library_.scan(root);
  if (log_)
    for (const std::string& m : library_.messages) log_("enhancements: " + m);
}

std::string TacticalModels::summary() const {
  if (library_.by_original.empty()) return "ship models: none in " + library_.root + "/Models";
  std::string s = "ship models:";
  for (const auto& [orig, i] : library_.by_original) s += " " + orig + " -> " + library_.ships[std::size_t(i)].name + ";";
  return s;
}

bool TacticalModels::ensure_renderer() {
  if (renderer_) return true;
  if (renderer_failed_) return false;
  auto r = std::make_unique<ModelRenderer>();
  std::string err;
  if (!r->init(err)) {
    renderer_failed_ = true;
    if (log_) log_("ship models: the model renderer could not start (" + err + "); original ships are drawn");
    return false;
  }
  renderer_ = std::move(r);
  return true;
}

// ---- reading ahead

void TacticalModels::start_preload(int texture_cap) {
  if (preload_.joinable() || library_.by_original.empty()) return;
  std::set<std::string> paths;
  for (const auto& [orig, i] : library_.by_original) {
    const std::string p = library_.ships[std::size_t(i)].variant_path("tactical");
    if (!p.empty()) paths.insert(p);
  }
  preload_cap_ = texture_cap;
  preload_ = std::thread([this, paths, texture_cap] {
    for (const std::string& p : paths) {
      auto a = std::make_unique<enhance::ModelAsset>();
      enhance::LoadOptions lo;
      lo.max_texture_size = texture_cap;
      std::string err;
      const Uint64 t0 = SDL_GetTicks();
      const bool ok = enhance::load_model(p, *a, lo, err);
      std::lock_guard<std::mutex> lock(preload_mutex_);
      if (ok) preloaded_[p] = std::move(a);
      else preload_errors_[p] = err;
      if (log_) {
        char b[160];
        std::snprintf(b, sizeof b, " (read ahead in %llu ms)", static_cast<unsigned long long>(SDL_GetTicks() - t0));
        log_("ship models: " + p + (ok ? std::string(b) : "; " + err));
      }
    }
  });
}

void TacticalModels::wait_preload() {
  if (preload_.joinable()) preload_.join();
}

bool TacticalModels::needs_loading(const Options& o) const {
  if (renderer_failed_) return false;
  if (o.stars && !(renderer_ && renderer_->sky_made())) return true;
  if (!o.ships) return false;
  if (tow_wanted() && towed_cap_ != o.texture_cap) return true;
  for (const auto& [orig, i] : library_.by_original)
    if (!loaded_.count(orig) || texture_cap_ != o.texture_cap) return true;
  return false;
}

void TacticalModels::load_now(const Options& o) {
  if (!ensure_renderer()) return;
  const Uint64 t0 = SDL_GetTicks();
  if (o.ships && !library_.by_original.empty()) {
    if (texture_cap_ != o.texture_cap) {
      renderer_->unload_all();
      loaded_.clear();
      texture_cap_ = o.texture_cap;
      towed_ = -1, towed_cap_ = -2;
    }
    for (const auto& [orig, i] : library_.by_original) upload_for(orig, o);
    load_towed(o);
  }
  if (o.stars) renderer_->make_sky(sky_settings());
  if (log_) log_("ship models: ready for battle in " + std::to_string(SDL_GetTicks() - t0) + " ms");
}

// ---- the towed scout

namespace {
constexpr const char* kTowed = "Garidian-Scout";
constexpr const char* kTower = "Garidian-Warbird";
// in the warbird's metres (+X port, +Y up, +Z ahead): clear of the wings, so it can be made out from afar
constexpr Vec3 kTowFrom{-8, 48, 120}, kTowTo{-690, 120, 640};
constexpr float kTowedScale = 10;   // the craft is 16 m long beside 1040 m: true to size it would not be seen at all
}  // namespace

bool TacticalModels::tow_wanted() const { return towing_ && library_.by_name(kTowed) && library_.by_name(kTower); }

void TacticalModels::load_towed(const Options& o) {
  if (!tow_wanted() || towed_cap_ == o.texture_cap) return;
  towed_cap_ = o.texture_cap;
  enhance::LoadOptions lo;
  lo.max_texture_size = o.texture_cap;
  std::string err;
  const std::string path = library_.by_name(kTowed)->variant_path("tactical");
  towed_ = path.empty() ? -1 : renderer_->load(path, lo, err);
  if (log_) log_(towed_ >= 0 ? "ship models: the scout in the warbird's tractor beam is shown" : "ship models: the towed scout is not shown; " + err);
}

// ---- models

TacticalModels::Loaded* TacticalModels::upload_for(const std::string& original, const Options& opt) {
  const auto it = loaded_.find(original);
  if (it != loaded_.end()) return it->second.handle >= 0 ? &it->second : nullptr;
  Loaded& l = loaded_[original];
  const enhance::ShipConfig* cfg = library_.for_original(original);
  if (!cfg || !ensure_renderer()) return nullptr;
  const std::string path = cfg->variant_path("tactical");
  if (path.empty()) {
    if (log_) log_("ship models: " + cfg->name + " has no model file; " + original + " stays original");
    return nullptr;
  }
  const Uint64 t0 = SDL_GetTicks();
  int h = -1;
  std::string err;
  // read ahead with the same texture size: take it; otherwise read it now
  wait_preload();
  std::unique_ptr<enhance::ModelAsset> ready;
  {
    std::lock_guard<std::mutex> lock(preload_mutex_);
    const auto p = preloaded_.find(path);
    if (p != preloaded_.end() && preload_cap_ == opt.texture_cap) ready = std::move(p->second);
    if (p != preloaded_.end()) preloaded_.erase(p);
  }
  if (ready) h = renderer_->upload(std::move(ready), path + "|" + std::to_string(opt.texture_cap));
  else {
    enhance::LoadOptions lo;
    lo.max_texture_size = opt.texture_cap;
    h = renderer_->load(path, lo, err);
  }
  if (h < 0) {
    if (log_) log_("ship models: " + err + "; " + original + " stays original");
    return nullptr;
  }
  l.handle = h;
  l.config = cfg;
  if (log_) {
    const enhance::ModelAsset& a = *renderer_->asset(h);
    char b[256];
    std::snprintf(b, sizeof b, "ship models: %s replaces %s (%zu triangles, %.0f MB on the card, ready in %llu ms)", cfg->name.c_str(),
                  original.c_str(), a.stats.triangles, double(renderer_->gpu_bytes()) / 1048576.0,
                  static_cast<unsigned long long>(SDL_GetTicks() - t0));
    log_(b);
  }
  return &l;
}

TacticalModels::Loaded* TacticalModels::model_for(const std::string& original, const space::CapturedObject& o, const Options& opt) {
  Loaded* l = upload_for(original, opt);
  if (!l || l->fitted) return l;
  const enhance::ModelAsset& a = *renderer_->asset(l->handle);
  // glTF (+X port, +Y up, +Z forward, metres) -> the original model's space (x starboard, y down, z forward),
  // then fitted to the original's size as ship.json asks
  const enhance::ShipFit& fit = l->config->fit;
  const Mat4 user = Mat4::translation(fit.offset) *
                    Mat4::rotation(enhance::from_euler_deg(fit.rotate_deg.x, fit.rotate_deg.y, fit.rotate_deg.z)) *
                    Mat4::scale({fit.scale, fit.scale, fit.scale});
  const Mat4 turn = Mat4::scale({-1, -1, 1});
  float s = 1;
  Vec3 shift;
  const float model_len = a.max.z - a.min.z, orig_len = o.extent_max[2] - o.extent_min[2];
  if (fit.mode != enhance::ShipFit::Mode::None && model_len > 1e-3f && orig_len > 1e-3f) {
    s = orig_len / model_len;
    if (fit.mode == enhance::ShipFit::Mode::OriginalBounds) {
      // the model's box centre (game axes, scaled) onto the original's
      const Vec3 mc{-(a.min.x + a.max.x) * 0.5f * s, -(a.min.y + a.max.y) * 0.5f * s, (a.min.z + a.max.z) * 0.5f * s};
      const Vec3 oc{(o.extent_min[0] + o.extent_max[0]) * 0.5f, (o.extent_min[1] + o.extent_max[1]) * 0.5f,
                    (o.extent_min[2] + o.extent_max[2]) * 0.5f};
      shift = oc - mc;
    }
  }
  l->fit = Mat4::translation(shift) * turn * Mat4::scale({s, s, s}) * user;
  l->fitted = true;
  if (log_) {
    char b[160];
    std::snprintf(b, sizeof b, "ship models: %s fitted to %s (scale %.4f)", l->config->name.c_str(), original.c_str(), double(s));
    log_(b);
  }
  return l;
}

void TacticalModels::prepare(const space::CapturedFrame& f, const Options& o, std::vector<char>& replaced) {
  replaced.assign(f.objects.size(), 0);
  if (!o.ships || library_.by_original.empty()) return;
  if (texture_cap_ != o.texture_cap) {  // texture quality changed: load again
    if (renderer_) renderer_->unload_all();
    loaded_.clear();
    texture_cap_ = o.texture_cap;
    towed_ = -1, towed_cap_ = -2;
  }
  load_towed(o);
  for (std::size_t i = 0; i < f.objects.size(); ++i) {
    const space::CapturedObject& obj = f.objects[i];
    if (obj.polygons == 0 || !library_.for_original(obj.model)) continue;
    replaced[i] = model_for(obj.model, obj, o) != nullptr;
  }
}

namespace {

// The original's projection (gl_view.cpp draw_scene, exact corners): view space (x right, y down, z ahead)
// to the clip space of the 640 x 480 picture, w = z; the card's depth is 1 / z.
Mat4 game_projection(const space::CapturedView& v, float offx, float offy, const float* frame) {
  Mat4 P;
  P.at(0, 0) = float(v.kx / 320.0);
  P.at(0, 2) = float((v.cx + v.ox + offx) / 320.0 - 1.0);
  P.at(1, 1) = float(-v.ky / 240.0);
  P.at(1, 2) = float(1.0 - (v.cy + v.oy + offy) / 240.0);
  P.at(2, 2) = 1, P.at(2, 3) = -2;
  P.at(3, 2) = 1, P.at(3, 3) = 0;
  Mat4 T;  // the picture's place in the target
  T.at(0, 0) = frame[0], T.at(1, 1) = frame[1], T.at(0, 3) = frame[2], T.at(1, 3) = frame[3];
  return T * P;
}
const Mat4 kFlip = Mat4::scale({1, 1, -1});  // the renderer's eye space looks down -z

// The camera's turn as matrices: world -> view (column vectors) and back. The original keeps row vectors:
// a world direction d is d · C in view space.
Mat4 world_to_view(const space::CapturedView& v) {
  Mat4 m;
  for (int r = 0; r < 3; ++r)
    for (int c = 0; c < 3; ++c) m.at(r, c) = v.camera[c * 3 + r];
  return m;
}
Mat4 view_to_world(const space::CapturedView& v) {
  Mat4 m;
  for (int r = 0; r < 3; ++r)
    for (int c = 0; c < 3; ++c) m.at(r, c) = v.camera[r * 3 + c];
  return m;
}

}  // namespace

ModelRenderer::SkySettings TacticalModels::sky_settings() const {
  ModelRenderer::SkySettings k;
  if (const char* e = SDL_getenv("AFU_SKYSEED")) k.seed = unsigned(std::strtoul(e, nullptr, 10));  // (tests)
  return k;
}

bool TacticalModels::sky(const Options& o) {
  if (!o.stars || !ensure_renderer()) return false;
  if (!renderer_->sky_made()) {
    const Uint64 t0 = SDL_GetTicks();
    renderer_->make_sky(sky_settings());
    if (log_) log_("stars: the sky made in " + std::to_string(SDL_GetTicks() - t0) + " ms");
  }
  return renderer_->sky_made();
}

void TacticalModels::draw_sky(const space::CapturedFrame& f, int view, int w, int h, float offx, float offy, const Options& o) {
  if (!renderer_ || view < 0 || std::size_t(view) >= f.views.size()) return;
  const space::CapturedView& v = f.views[std::size_t(view)];
  if (static const bool log_sky = SDL_getenv("AFU_SKYLOG") != nullptr; log_sky && log_) {  // (tests) the camera per frame
    char b[200];
    std::snprintf(b, sizeof b, "sky %llu kx %.1f ky %.1f view %d ahead %.3f %.3f %.3f right %.3f %.3f %.3f", static_cast<unsigned long long>(SDL_GetTicks()), v.kx, v.ky, view,
                  double(v.camera[2]), double(v.camera[5]), double(v.camera[8]), double(v.camera[0]), double(v.camera[3]), double(v.camera[6]));
    log_(b);
  }
  // (projection x flip) x (flip x world_to_view): the sky's frame is the game's world
  renderer_->draw_sky(kFlip * world_to_view(v), game_projection(v, offx, offy, o.frame) * kFlip, h, 1.0f, 1.0f);
  (void)w;
}

void TacticalModels::add_glow(unsigned tex, int w, int h, unsigned fbo, const std::vector<std::array<int, 4>>& rects, const Options& o) {
  if (!renderer_) return;
  float strength = 0.8f, threshold = 0.25f;
  if (const char* e = SDL_getenv("AFU_MODELGLOW")) std::sscanf(e, "%f,%f", &strength, &threshold);  // (tuning)
  renderer_->add_glow(tex, w, h, fbo, rects, strength * o.emission, threshold);
}

void TacticalModels::draw_view(const space::CapturedFrame& f, int view, const std::vector<char>& replaced, int w, int h,
                               float offx, float offy, const Options& o) {
  if (!renderer_ || view < 0 || std::size_t(view) >= f.views.size()) return;
  bool any = false;
  for (std::size_t i = 0; i < f.objects.size(); ++i) any |= replaced[i] && f.objects[i].view == view;
  if (!any) return;
  if (start_ms_ < 0) start_ms_ = double(SDL_GetTicks());
  const double t = (double(SDL_GetTicks()) - start_ms_) / 1000.0;
  const space::CapturedView& v = f.views[std::size_t(view)];

  const Mat4 P = game_projection(v, offx, offy, o.frame);
  RenderCamera cam;
  cam.view = kFlip;
  cam.projection = P * kFlip;
  cam.eye = {0, 0, 0};
  cam.fov_y = v.ky > 0 ? float(2.0 * std::atan(240.0 / v.ky)) : 0.8f;
  cam.width = w;
  cam.height = h;

  // The lights (view space: x right, y down, z ahead). The key light is the game's own sun (the first replaced
  // object's first light, as the original lit its corners; fixed in the world), casting shadows; a faint
  // cool light from beyond the ship catches its edges (stronger, it glares across surfaces seen at a slant);
  // a faint fill keeps the far side from going flat black; the ambient light comes from the game's ambient
  // (about 0.55, far too flat at full strength), shaped and tinted by the generated sky.
  float key = 2.4f, rim = 0.25f, fill = 0.1f, ambient = 0.07f;
  if (const char* e = SDL_getenv("AFU_MODELLIGHT")) std::sscanf(e, "%f,%f,%f,%f", &key, &rim, &fill, &ambient);  // (tuning)
  std::vector<RenderLight> lights;
  RenderEnvironment env;
  env.star_count = 0;
  const float lc[3] = {float(std::clamp(f.light_colour[0], 0, 255)) / 255.0f, float(std::clamp(f.light_colour[1], 0, 255)) / 255.0f,
                       float(std::clamp(f.light_colour[2], 0, 255)) / 255.0f};
  Vec3 key_toward = enhance::normalized(Vec3{-0.4f, -0.6f, -1.0f});
  float game_ambient = 0.3f;
  for (std::size_t i = 0; i < f.objects.size(); ++i) {
    const space::CapturedObject& obj = f.objects[i];
    if (!replaced[i] || obj.view != view) continue;
    const float* R = obj.rotation;
    for (int k = 0; k < obj.light_count && k < 2; ++k) {
      const float* d = obj.light_direction[k];
      // row vectors: d_view = d · R; the original lights a corner by dot(d, normal): d points at the light
      const Vec3 toward = enhance::normalized(Vec3{d[0] * R[0] + d[1] * R[3] + d[2] * R[6], d[0] * R[1] + d[1] * R[4] + d[2] * R[7],
                                                   d[0] * R[2] + d[1] * R[5] + d[2] * R[8]});
      RenderLight l;
      l.type = RenderLight::Type::Directional;
      l.direction = -toward;
      const float k3 = k == 0 ? key : key * 0.35f;
      for (int c = 0; c < 3; ++c) l.colour[c] = lc[c] * k3;
      l.shadows = o.shadows && k == 0;
      lights.push_back(l);
      if (k == 0) key_toward = toward;
      if (static const bool log_light = SDL_getenv("AFU_SKYLOG") != nullptr; log_light && log_) {  // (tests)
        // the light in the world: view -> world with the camera
        const float* C = v.camera;
        const Vec3 w{C[0] * toward.x + C[1] * toward.y + C[2] * toward.z, C[3] * toward.x + C[4] * toward.y + C[5] * toward.z,
                     C[6] * toward.x + C[7] * toward.y + C[8] * toward.z};
        char b[200];
        std::snprintf(b, sizeof b, "light %d view %.2f %.2f %.2f world %.2f %.2f %.2f ambient %.2f colour %d %d %d", k, double(toward.x),
                      double(toward.y), double(toward.z), double(w.x), double(w.y), double(w.z), double(obj.ambient), f.light_colour[0],
                      f.light_colour[1], f.light_colour[2]);
        log_(b);
      }
    }
    game_ambient = obj.ambient;
    break;
  }
  if (lights.empty()) {  // no light recorded: from the upper left, behind the camera
    RenderLight l;
    l.direction = -key_toward;
    for (int c = 0; c < 3; ++c) l.colour[c] = lc[c] * key;
    l.shadows = o.shadows;
    lights.push_back(l);
  }
  {  // the rim light: from beyond the ship, on the side away from the key light, a little from above
    Vec3 side{-key_toward.x, 0, 0};
    const Vec3 toward = enhance::normalized(Vec3{side.x * 0.8f, -0.45f, 1.0f});
    RenderLight l;
    l.direction = -toward;
    l.colour[0] = 0.55f * rim, l.colour[1] = 0.68f * rim, l.colour[2] = 1.0f * rim;
    lights.push_back(l);
  }
  if (fill > 0) {  // the fill: opposite the key light, from below
    const Vec3 toward = enhance::normalized(Vec3{-key_toward.x, std::fabs(key_toward.y) * 0.5f + 0.4f, -key_toward.z * 0.3f});
    RenderLight l;
    l.direction = -toward;
    l.colour[0] = 0.5f * fill, l.colour[1] = 0.62f * fill, l.colour[2] = 0.85f * fill;
    lights.push_back(l);
  }
  const float a = std::clamp(game_ambient, 0.0f, 1.0f) * ambient;
  const Vec3 amb{lc[0] * a * 0.8f + 0.012f, lc[1] * a * 0.88f + 0.014f, lc[2] * a + 0.02f};
  for (int c = 0; c < 3; ++c) env.sky[c] = (&amb.x)[c], env.ground[c] = (&amb.x)[c] * 0.5f;
  const bool sky_light = o.stars && renderer_->sky_made();
  renderer_->set_environment(sky_light, view_to_world(v), amb, 1.0f);
  renderer_->begin(cam, env, lights);
  for (std::size_t i = 0; i < f.objects.size(); ++i) {
    const space::CapturedObject& obj = f.objects[i];
    if (!replaced[i] || obj.view != view) continue;
    const auto it = loaded_.find(obj.model);
    if (it == loaded_.end() || it->second.handle < 0) continue;
    // view space = R^T p + origin (the original keeps row vectors: p · R)
    Mat4 place;
    for (int r = 0; r < 3; ++r)
      for (int c = 0; c < 3; ++c) place.at(r, c) = obj.rotation[c * 3 + r];
    place.at(0, 3) = obj.origin[0], place.at(1, 3) = obj.origin[1], place.at(2, 3) = obj.origin[2];
    ModelRenderer::Instance in;
    in.model = it->second.handle;
    in.world = place * it->second.fit;
    in.config = it->second.config;
    in.time = t;
    in.emission_scale = o.emission * (in.config ? in.config->tactical_emission : 1.0f);
    in.shadows = o.shadows;
    if (in.config) {
      const auto vt = in.config->variants.find("tactical");
      if (vt != in.config->variants.end()) in.lod_rules = &vt->second.lods;
      const auto idle = in.config->animations.find("idle");
      const enhance::ModelAsset* as = renderer_->asset(in.model);
      if (as && idle != in.config->animations.end() && !idle->second.empty())
        for (std::size_t k = 0; k < as->animations.size(); ++k)
          if (as->animations[k].name == idle->second[0]) {
            in.animation = int(k);
            in.animation_time = float(std::fmod(t, std::max(1e-3, double(as->animations[k].duration))));
          }
    }
    renderer_->add(in);
    // (not in the small views of the panels: they show the ship alone)
    if (in.config && towing_ && towed_ >= 0 && v.x1 - v.x0 >= 200 && in.config == library_.by_name(kTower)) {
      const Mat4 ship = in.world;
      const float st = float(t);
      const Vec3 to = kTowTo + Vec3{6 * std::sin(st * 0.7f), 4 * std::sin(st * 0.9f + 1), 5 * std::sin(st * 0.5f + 2)};
      ModelRenderer::Instance s;
      s.model = towed_;
      s.config = library_.by_name(kTowed);
      s.world = ship * Mat4::translation(to) *
                Mat4::rotation(enhance::from_euler_deg(-6 + 3 * std::sin(st * 0.6f), 25 + 4 * std::sin(st * 0.35f), 8 + 4 * std::sin(st * 0.8f))) *
                Mat4::scale({kTowedScale, kTowedScale, kTowedScale});
      s.time = t;
      s.emission_scale = o.emission * s.config->tactical_emission;
      s.shadows = false;
      const auto vt = s.config->variants.find("tactical");
      if (vt != s.config->variants.end()) s.lod_rules = &vt->second.lods;
      renderer_->add(s);
      RenderBeam b;
      b.a = ship.point(kTowFrom), b.b = ship.point(to);
      const Vec3 one = ship.point({1, 0, 0}) - ship.point({0, 0, 0});
      const float unit = std::sqrt(one.x * one.x + one.y * one.y + one.z * one.z);
      b.width_a = 20 * unit, b.width_b = 34 * unit;
      b.colour[0] = 0.15f, b.colour[1] = 0.5f, b.colour[2] = 1.5f;
      b.tractor = true;
      b.time = st;
      renderer_->add(b);
    }
  }
  RenderQuality q;
  q.lod_bias = o.lod_bias;
  q.emission_scale = 1;
  ModelRenderer::InlineOptions io;
  io.game_depth = true;
  io.depth_scale = 1;
  io.exposure = 0.9f;
  io.shadows = o.shadows;
  io.shadow_size = 2048;
  renderer_->render_inline(io, q);
}

std::vector<std::array<float, 3>> TacticalModels::attachment_points(const space::CapturedObject& obj,
                                                                  const std::string& kind) const {
  std::vector<std::array<float, 3>> out;
  const auto it = loaded_.find(obj.model);
  if (!renderer_ || it == loaded_.end() || it->second.handle < 0 || !it->second.fitted) return out;
  const enhance::ModelAsset* as = renderer_->asset(it->second.handle);
  if (!as) return out;
  Mat4 place;  // as draw_view: view space = R^T p + origin
  for (int r = 0; r < 3; ++r)
    for (int c = 0; c < 3; ++c) place.at(r, c) = obj.rotation[c * 3 + r];
  place.at(0, 3) = obj.origin[0], place.at(1, 3) = obj.origin[1], place.at(2, 3) = obj.origin[2];
  const Mat4 world = place * it->second.fit;
  for (const auto& a : as->attachments)
    if (a.kind == kind) {
      const Vec3 p = world.point(a.position);
      out.push_back({p.x, p.y, p.z});
    }
  return out;
}

}  // namespace afu::platform
