// SPDX-License-Identifier: GPL-3.0-or-later
// See gpu_capture.h.
#include "afu/space/gpu_capture.h"

#include <algorithm>
#include <cstring>
#include <iterator>

#include "afu/space/mem.h"

namespace afu::space {

GpuCapture* GpuCapture::active = nullptr;

namespace {
std::int32_t i32(Mem& m, std::uint32_t a) { return std::int32_t(m.r32(a)); }
}  // namespace

void GpuCapture::start_frame(Mem& m) {
  started_ = true;
  std::vector<CapturedStarPixel> stars = std::move(f_.stars);  // (the stars come before the 3D)
  f_ = CapturedFrame{};
  f_.stars = std::move(stars);
  f_.valid = true;
  pending_.clear();
  screen_ = m.r32(m.g(0x10534c));
  if (stamp_.size() != kPixels) {
    stamp_.assign(kPixels, 0);
    first_.assign(kPixels, 0);
    written_.assign(kPixels, 0);
    start_.assign(kPixels, 0);
  }
  if (++frame_no_ == 0) {  // (after 2^32 frames: the stamps start again)
    std::fill(stamp_.begin(), stamp_.end(), 0);
    frame_no_ = 1;
  }
  for (std::uint32_t i = 0; i < kPixels; i += 4) {  // the screen as the 3D begins
    const std::uint32_t v = m.r32(screen_ + i);
    start_[i] = std::uint8_t(v), start_[i + 1] = std::uint8_t(v >> 8), start_[i + 2] = std::uint8_t(v >> 16),
    start_[i + 3] = std::uint8_t(v >> 24);
  }
}

void GpuCapture::view_begins(Mem& m) {
  if (!started_) start_frame(m);
  CapturedView v;
  v.kx = m.rd(m.g(0x211e74));
  v.ky = m.rd(m.g(0x211e7c));
  v.depth_scale = m.rd(m.g(0x1024c4));
  v.cx = i32(m, m.g(0x211ecc));
  v.cy = i32(m, m.g(0x211ec8));
  const std::uint32_t pitch = m.r32(m.g(0x211f14));
  const std::uint32_t origin = m.r32(m.g(0x2114ac)) + m.r32(m.g(0x211ed8));
  const std::uint32_t offset = origin - screen_;
  v.ox = std::int32_t(offset % 640);
  v.oy = std::int32_t(offset / 640);
  v.x0 = i32(m, m.g(0x211efc));
  v.x1 = i32(m, m.g(0x211ee0));
  v.y0 = i32(m, m.g(0x211f18));
  v.y1 = i32(m, m.g(0x211edc));
  m.rfv(m.g(0x211e94), v.camera, 9);
  m.rfv(m.g(0x211f2c), v.camera_at, 3);
  // only the full-detail layout: the view drawn straight into the 640-wide screen, one pixel per pixel
  if (pitch != 640 || m.r32(m.g(0x211ed8)) != 0 || m.r32(m.g(0x16cad0)) != 0 || offset >= kPixels) f_.valid = false;
  f_.views.push_back(v);
}

void GpuCapture::corners(Mem& m, std::uint32_t list_a, std::uint32_t list_b, std::int32_t count) {
  pending_.resize(count > 0 ? std::size_t(count) : 0);
  bool normals = false;
  for (std::size_t k = 0; k < pending_.size(); ++k) {
    const std::uint32_t a = list_a + 0x1c * std::uint32_t(k), b = list_b + 0x10 * std::uint32_t(k);
    CapturedCorner& c = pending_[k];
    c.x = m.rf(b);
    c.y = m.rf(b + 4);
    c.z = m.rf(b + 8);
    c.fog = i32(m, a + 0xc);
    c.light = i32(m, a + 0x10);
    c.u = i32(m, a + 0x14);
    c.v = i32(m, a + 0x18);
    if (k < kMaxCorners && normal_set_[k]) {
      c.nx = normal_[k][0], c.ny = normal_[k][1], c.nz = normal_[k][2];
      c.has_normal = normals = true;
    }
  }
  std::fill(std::begin(normal_set_), std::end(normal_set_), false);
  pending_lights_ = -1;
  if (normals) {  // the lights now (the same set as the last polygon's, usually)
    CapturedLights l;
    l.count = std::clamp(i32(m, m.g(0x23707c)), 0, 10);
    l.ambient = m.rf(m.g(0x237088));
    for (std::int32_t i = 0; i < l.count; ++i)
      for (int j = 0; j < 3; ++j) l.direction[i][j] = m.rf(m.g(0x236f64) + 0x1c * std::uint32_t(i) + 0x10 + 4 * std::uint32_t(j));
    const bool same = !f_.lights.empty() && f_.lights.back().count == l.count && f_.lights.back().ambient == l.ambient &&
                      std::memcmp(f_.lights.back().direction, l.direction, sizeof l.direction) == 0;
    if (!same) f_.lights.push_back(l);
    pending_lights_ = std::int32_t(f_.lights.size()) - 1;
  }
}

void GpuCapture::cancel() { pending_.clear(); }

std::uint32_t GpuCapture::texture_of(Mem& m, std::uint32_t address) {
  const std::int32_t w = i32(m, address + 0xc), h = i32(m, address + 0x10);
  const std::uint32_t at = m.r32(address + 0x14);
  if (w <= 0 || h <= 0 || w > 2048 || h > 2048) {
    f_.valid = false;
    return 0xffffffff;
  }
  // 64 pixels spread over the texture: the same address can hold another picture later in the frame
  const std::uint32_t size = std::uint32_t(w) * std::uint32_t(h);
  std::uint64_t probe = 0xcbf29ce484222325ull;
  for (std::uint32_t k = 0; k < 64; ++k) probe = (probe ^ m.r8(at + std::uint32_t(std::uint64_t(size) * k / 64))) * 0x100000001b3ull;
  for (std::size_t i = f_.textures.size(); i-- > 0;)  // (the latest first)
    if (f_.textures[i].address == address && f_.textures[i].pixels_at == at && f_.textures[i].width == w &&
        f_.textures[i].height == h && f_.textures[i].probe == probe)
      return std::uint32_t(i);
  CapturedTexture t;
  t.address = address;
  t.pixels_at = at;
  t.width = w;
  t.height = h;
  t.pixels.resize(std::size_t(w) * std::size_t(h));
  std::uint64_t hash = 0xcbf29ce484222325ull;
  auto mix = [&](std::uint8_t b) { hash = (hash ^ b) * 0x100000001b3ull; };
  for (int k = 0; k < 4; ++k) mix(std::uint8_t(w >> (8 * k))), mix(std::uint8_t(h >> (8 * k)));
  for (std::size_t k = 0; k < t.pixels.size(); ++k) {
    t.pixels[k] = m.r8(at + std::uint32_t(k));
    mix(t.pixels[k]);
  }
  t.hash = hash;
  t.probe = probe;
  f_.textures.push_back(std::move(t));
  return std::uint32_t(f_.textures.size() - 1);
}

void GpuCapture::polygon(Mem& m, std::uint32_t list, std::int32_t count, std::uint32_t colour, std::uint32_t style,
                         std::int32_t translucency) {
  if (!started_) start_frame(m);
  if (f_.views.empty()) view_begins(m);
  CapturedPolygon p;
  p.view = std::int32_t(f_.views.size() - 1);
  p.first = std::int32_t(f_.corners.size());
  p.translucency = translucency;
  p.object = object_;
  if (object_ >= 0) f_.objects[std::size_t(object_)].polygons++;
  if (!pending_.empty()) {
    f_.corners.insert(f_.corners.end(), pending_.begin(), pending_.end());
    p.count = std::int32_t(pending_.size());
    p.lights = pending_lights_;
    pending_.clear();
  } else {
    // drawn without the emitter: the corners rebuilt from their screen positions and depths
    const CapturedView& v = f_.views.back();
    for (std::int32_t k = 0; k < count; ++k) {
      const std::uint32_t a = list + 0x1c * std::uint32_t(k);
      const std::int32_t depth = i32(m, a + 8);
      CapturedCorner c;
      c.z = depth > 0 ? float(1048575.0 / double(depth)) : 1.0f;
      c.x = v.kx != 0 ? float((double(i32(m, a)) - v.cx) * c.z / v.kx) : 0.0f;
      c.y = v.ky != 0 ? float((double(i32(m, a + 4)) - v.cy) * c.z / v.ky) : 0.0f;
      c.fog = i32(m, a + 0xc);
      c.light = i32(m, a + 0x10);
      c.u = i32(m, a + 0x14);
      c.v = i32(m, a + 0x18);
      f_.corners.push_back(c);
    }
    p.count = count;
    p.from_view = false;
  }
  const std::uint32_t kind = style & 0x1f;
  const bool textured = kind == 1 || kind == 2 || kind == 5 || kind == 6 || (kind >= 8 && kind <= 11);
  if (textured) {
    const std::uint32_t t = texture_of(m, colour);
    p.texture = t == 0xffffffff ? -1 : std::int32_t(t);
  } else {
    p.colour = m.r8(m.g(0x23db84) + colour);
  }
  f_.polygons.push_back(p);
}

void GpuCapture::filler(bool known, std::uint8_t kind, bool depth, bool tex, bool shade, bool fog, bool zero_skip,
                        bool translucent) {
  if (!known) f_.valid = false;
  if (f_.polygons.empty()) return;
  CapturedPolygon& p = f_.polygons.back();
  if (p.chosen) return;  // (the polygon's other triangles use the same filler)
  p.chosen = true;
  p.kind = kind;
  p.depth = depth;
  p.tex = tex;
  p.shade = shade;
  p.fog = fog;
  p.zero_skip = zero_skip;
  p.translucent = translucent;
  if (tex && p.texture < 0) f_.valid = false;
}

const GpuCapture::ModelInfo* GpuCapture::model_info(Mem& m, std::uint32_t model) {
  if (model == 0) return nullptr;
  const auto it = models_.find(model);
  if (it != models_.end()) return &it->second;
  // the model cache (models.cpp load_model): entries of 0x5c bytes, name at +0, model at +0x54, next at +0x58
  std::uint32_t entry = m.r32(m.g(0x2369a8));
  for (int guard = 0; entry != 0 && guard < 4096; ++guard, entry = m.r32(entry + 0x58)) {
    if (m.r32(entry + 0x54) != model) continue;
    ModelInfo info;
    for (std::uint32_t k = 0; k < 0x50; ++k) {
      const char c = char(m.r8(entry + k));
      if (!c) break;
      info.name += char(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    }
    const std::size_t slash = info.name.find_last_of("\\/");
    if (slash != std::string::npos) info.name = info.name.substr(slash + 1);
    // the vertices' bounds (submesh records of 0x2c bytes: +0 vertex count, +0xc vertices of 3 floats)
    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
    const std::int32_t n = std::int32_t(m.r32(model + 4));
    std::uint32_t sm = m.r32(model + 8);
    for (std::int32_t i = 0; i < (n < 0 ? -n : n) && i < 512; ++i, sm += 0x2c) {
      std::int32_t vc = std::int32_t(m.r32(sm));
      if (vc < 0) vc = -vc;
      const std::uint32_t v = m.r32(sm + 0xc);
      for (std::int32_t k = 0; k < vc && k < 20000; ++k)
        for (int j = 0; j < 3; ++j) {
          const float f = m.rf(v + 0xc * std::uint32_t(k) + 4 * std::uint32_t(j));
          lo[j] = std::min(lo[j], f), hi[j] = std::max(hi[j], f);
        }
    }
    for (int j = 0; j < 3; ++j) info.min[j] = lo[j] <= hi[j] ? lo[j] : 0, info.max[j] = lo[j] <= hi[j] ? hi[j] : 0;
    return &(models_[model] = std::move(info));
  }
  return nullptr;
}

void GpuCapture::begin_object(Mem& m, std::uint32_t obj) {
  if (!started_) start_frame(m);
  if (f_.views.empty()) view_begins(m);
  const std::uint32_t lod = m.r32(obj + 0x18);
  const ModelInfo* info = lod ? model_info(m, m.r32(lod + 8)) : nullptr;
  if (!info) { object_ = -1; return; }
  CapturedObject o;
  o.model = info->name;
  o.view = std::int32_t(f_.views.size() - 1);
  m.rfv(m.g(0x211e94), f_.views.back().camera, 9);  // (render_object turns the object by this camera)
  m.rfv(m.g(0x211f2c), f_.views.back().camera_at, 3);
  o.address = obj;
  m.rfv(m.g(0x2132cc), o.rotation, 9);
  m.rfv(m.g(0x236974), o.origin, 3);
  for (int j = 0; j < 3; ++j) o.extent_min[j] = info->min[j], o.extent_max[j] = info->max[j];
  f_.objects.push_back(std::move(o));
  object_ = std::int32_t(f_.objects.size() - 1);
}

void GpuCapture::end_object(Mem& m) {
  if (object_ >= 0) {  // the lights as lights_for_object turned them into the object's frame
    CapturedObject& o = f_.objects[std::size_t(object_)];
    o.light_count = std::clamp(i32(m, m.g(0x23707c)), 0, 4);
    o.ambient = m.rf(m.g(0x237088));
    for (std::int32_t i = 0; i < o.light_count; ++i)
      for (int j = 0; j < 3; ++j) o.light_direction[i][j] = m.rf(m.g(0x236f64) + 0x1c * std::uint32_t(i) + 0x10 + 4 * std::uint32_t(j));
  }
  object_ = -1;
}

bool GpuCapture::finish(Mem& m, CapturedFrame& out) {
  if (!started_) {
    f_.stars.clear();
    return false;
  }
  started_ = false;
  pending_.clear();
  object_ = -1;
  f_.mine.assign(kPixels, 0);
  f_.under.resize(kPixels);
  f_.over.assign(kPixels, 0);
  for (std::uint32_t i = 0; i < kPixels; i += 4) {
    const std::uint32_t v = m.r32(screen_ + i);
    for (std::uint32_t k = 0; k < 4; ++k) {
      const std::uint32_t j = i + k;
      const std::uint8_t now = std::uint8_t(v >> (8 * k));
      const bool mine = stamp_[j] == frame_no_ && written_[j] == now;
      f_.mine[j] = mine;
      f_.under[j] = mine ? first_[j] : now;
      f_.over[j] = !mine && now != start_[j];
    }
  }
  f_.shade.resize(33 * 256);
  for (std::uint32_t k = 0; k < f_.shade.size(); ++k) f_.shade[k] = m.r8(m.g(0x24e384) + k);
  f_.light_colour[0] = i32(m, m.g(0x237098));
  f_.light_colour[1] = i32(m, m.g(0x237094));
  f_.light_colour[2] = i32(m, m.g(0x237090));
  f_.haze = std::uint8_t(m.r32(m.g(0x260490)));
  f_.fog.resize(17 * 256);
  for (std::uint32_t k = 0; k < f_.fog.size(); ++k) f_.fog[k] = m.r8(m.g(0x23c784) + k);
  const bool any = f_.valid && !f_.polygons.empty();
  out = std::move(f_);
  f_ = CapturedFrame{};
  return any;
}

}  // namespace afu::space
