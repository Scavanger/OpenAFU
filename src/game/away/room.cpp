// SPDX-License-Identifier: GPL-3.0-or-later
// The away-team screen in the native engine; see afu/away/room.h.
#include "afu/away/room.h"
#include "afu/away/load.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <fstream>

#include "afu/sprite.h"

namespace afu::away {

namespace {

std::int16_t r16(std::span<const std::uint8_t> s, std::size_t at) { std::int16_t v; std::memcpy(&v, &s[at], 2); return v; }
std::int32_t r32(std::span<const std::uint8_t> s, std::size_t at) { std::int32_t v; std::memcpy(&v, &s[at], 4); return v; }
void w16(std::span<std::uint8_t> s, std::size_t at, std::int32_t v) { std::int16_t x = std::int16_t(v); std::memcpy(&s[at], &x, 2); }
void w32(std::span<std::uint8_t> s, std::size_t at, std::int32_t v) { std::memcpy(&s[at], &v, 4); }

namespace spr = sprite::spr;

std::int32_t shown(std::span<const std::uint8_t> s, std::size_t at) {
  const std::int32_t v = r16(s, at);
  return (s[spr::kFlags] & spr::kScaled) ? (v * r32(s, spr::kScale) + 0x80) >> 8 : v;
}

std::string lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

// The native engine's services for the sprite player; sounds go to room.sounds when set.
class Host : public sprite::SpriteHost {
 public:
  Host(Room& room, SpriteBank& bank) : room_(room), bank_(bank) {}
  std::uint8_t data8(std::uint32_t p) override { return bank_.data8(p); }
  std::uint32_t data32(std::uint32_t p) override { return bank_.data32(p); }
  std::int32_t clock() override { return room_.clock; }
  std::int32_t rand() override {  // Watcom rand()
    room_.rand_state = room_.rand_state * 0x41c64e6du + 0x3039u;
    return std::int32_t((room_.rand_state >> 16) & 0x7fff);
  }
  bool sound_off() override { return room_.sounds == nullptr; }
  std::int32_t sound_volume() override { return 0x7fff; }
  void sound_free(std::uint32_t h) override { if (room_.sounds) room_.sounds->free(h); }
  std::uint32_t sound_from_data(std::uint32_t data, std::int32_t length, std::uint32_t name) override {
    if (!room_.sounds || length <= 0) return 0;
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(length));
    for (std::int32_t k = 0; k < length; ++k) bytes[std::size_t(k)] = bank_.data8(data + std::uint32_t(k));
    return room_.sounds->from_data(std::move(bytes), name ? text(name) : std::string());
  }
  std::string sound_name(std::uint32_t h) override { return room_.sounds ? room_.sounds->name(h) : std::string(); }
  std::uint32_t sound_load(std::uint32_t name, std::int32_t channel, std::int32_t volume) override {
    return room_.sounds ? room_.sounds->play_file(text(name), channel, volume) : 0;
  }
  void sound_rewind(std::uint32_t h) override { if (room_.sounds) room_.sounds->rewind(h); }
  void sound_play(std::uint32_t h, std::int32_t volume) override { if (room_.sounds) room_.sounds->play(h, volume); }
  bool sound_playing(std::uint32_t h) override { return room_.sounds && room_.sounds->playing(h); }
  void set_palette(std::uint32_t data) override { if (room_.on_palette) room_.on_palette(data); }
  void redraw(std::span<std::uint8_t>) override {}  // the native engine redraws the whole screen every frame
  void fatal(const char*) override {}
  std::span<std::uint8_t> sub() override {  // the object the running sprite shows (+0xa4)
    if (!current || current->object < 0 || !room_.owner) return {};
    return room_.owner(current->object);
  }
  Actor* current = nullptr;  // the actor whose program runs
  std::span<std::uint8_t> path() override { return {}; }
  void buffer_box(std::int16_t box[4]) override { box[0] = box[1] = box[2] = box[3] = 0; }

 private:
  std::string text(std::uint32_t p) {
    std::string out;
    for (std::uint32_t k = 0; k < 64; ++k) {
      const std::uint8_t c = bank_.data8(p + k);
      if (!c) break;
      out += char(c);
    }
    return out;
  }
  Room& room_;
  SpriteBank& bank_;
};

}  // namespace

// ---------------------------------------------------------------- regions

std::optional<std::vector<Region>> parse_regions(std::span<const std::uint8_t> f) {
  if (f.size() < 2) return std::nullopt;
  const int count = r16(f, 0);
  std::vector<Region> out;
  for (int k = 0; k < count; ++k) {
    const std::size_t e = 2 + 8 * std::size_t(k);
    if (e + 8 > f.size()) return std::nullopt;
    Region r;
    r.id = r32(f, e);
    const std::size_t at = std::size_t(r32(f, e + 4));
    if (at + 4 > f.size()) return std::nullopt;
    r.state = f[at];
    const int n = f[at + 3];
    if (at + 4 + 6 * std::size_t(n) > f.size()) return std::nullopt;
    for (int v = 0; v < n; ++v) {
      const std::size_t p = at + 4 + 6 * std::size_t(v);
      r.polygon.push_back({r16(f, p), r16(f, p + 2), r16(f, p + 4)});
    }
    const std::size_t links = at + 4 + 6 * std::size_t(n);
    if (links < f.size()) {
      const int m = f[links];
      for (int l = 0; l < m && links + 2 + 2 * std::size_t(l) < f.size(); ++l)
        r.links.push_back({std::int8_t(f[links + 1 + 2 * std::size_t(l)]), f[links + 2 + 2 * std::size_t(l)]});
    }
    out.push_back(std::move(r));
  }
  return out;
}

bool contains(const Region& r, int x, int y) {
  bool inside = false;
  const int n = int(r.polygon.size());
  for (int i = 0, j = n - 1; i < n; j = i++) {
    const Vertex& a = r.polygon[std::size_t(i)];
    const Vertex& b = r.polygon[std::size_t(j)];
    if (((a.y <= y && y < b.y) || (b.y <= y && y < a.y)) && x < a.x + (y - a.y) * (b.x - a.x) / (b.y - a.y))
      inside = !inside;
  }
  return inside;
}

const Region* region_at(const std::vector<Region>& regions, int x, int y, int mode) {
  if (mode == 0) {
    for (const Region& r : regions)
      if (r.state == 1 && contains(r, x, y)) return &r;
    return nullptr;
  }
  const Region* state0 = nullptr;
  for (const Region& r : regions) {
    if (!contains(r, x, y)) continue;
    if (r.state == 1) return &r;
    if (r.state == 0) state0 = &r;
  }
  if (mode == 1) return state0;
  const Region* fallback = nullptr;
  for (int d = 1; d < 11; ++d)
    for (int dx = -d; dx <= d; ++dx)
      for (int dy = -d; dy <= d; ++dy)
        for (const Region& r : regions) {
          if (!contains(r, x + dx, y + dy)) continue;
          if (r.state == 1) return &r;
          if (!fallback) fallback = &r;
        }
  return fallback;
}

int plane_size(const Region& r, int px, int py) {
  // Newell's method over the vertices (x, y, size), single-precision sums as in the original
  float a = 0, b = 0, c = 0, sx = 0, sy = 0, sz = 0;
  const int n = int(r.polygon.size());
  for (int i = 0; i < n; ++i) {
    const Vertex& p = r.polygon[std::size_t(i)];
    const Vertex& q = r.polygon[std::size_t((i + 1) % n)];
    a = float((long double)((p.y - q.y) * (p.size + q.size)) + a);
    b = float((long double)((p.size - q.size) * (p.x + q.x)) + b);
    c = float((long double)((p.x - q.x) * (p.y + q.y)) + c);
    sx = float((long double)p.x + sx);
    sy = float((long double)p.y + sy);
    sz = float((long double)p.size + sz);
  }
  float len2 = float((long double)c * c + (long double)a * a + (long double)b * b);
  if (len2 < 0) len2 = 0;
  const float f = float(std::sqrt(double(len2)));
  const long double d = -((long double)sz * c + (long double)sx * a + (long double)sy * b);
  const std::int32_t t = std::int32_t(d);  // the game truncates (control word set by __CHP)
  const long double e = -((long double)t / ((long double)n * f)) - (long double)px * ((long double)a / f) -
                        (long double)py * ((long double)b / f);
  const std::int32_t t2 = std::int32_t(e);
  return std::int32_t((long double)t2 / ((long double)c / f));
}

std::optional<int> size_at(const std::vector<Region>& regions, int x, int y, int mode, std::int32_t* region_id) {
  if (regions.empty()) {
    if (region_id) *region_id = -1;
    return 256;
  }
  const Region* r = region_at(regions, x, y, mode);
  if (!r) return std::nullopt;
  if (region_id) *region_id = r->id;
  int s = plane_size(*r, x, y);
  if (s >= 0x12d) s = 0x100;
  else if (s < 2) s = 2;
  return s;
}

// ---------------------------------------------------------------- sprite files

int SpriteBank::load(const std::string& name) {
  const std::string want = lower(name);
  for (std::size_t i = 0; i < names_.size(); ++i)
    if (names_[i] == want) return int(i);
  auto bytes = loader_ ? loader_(want) : find_game_file(folders_, want);
  if (!bytes) return -1;
  files_.push_back(std::move(*bytes));
  names_.push_back(want);
  return int(files_.size() - 1);
}

std::uint8_t SpriteBank::data8(std::uint32_t p) const {
  const std::size_t f = p >> 24, off = p & 0xffffff;
  if (f >= files_.size() || off >= files_[f].size()) return 0;
  return files_[f][off];
}

std::uint32_t SpriteBank::data32(std::uint32_t p) const {
  return std::uint32_t(data8(p) | data8(p + 1) << 8 | data8(p + 2) << 16 | data8(p + 3) << 24);
}

const sprite::Picture* SpriteBank::picture(std::uint32_t data) {
  if (!data) return nullptr;
  for (const auto& [d, pic] : pictures_)
    if (d == data) return pic.get();
  const std::size_t f = data >> 24;
  std::unique_ptr<sprite::Picture> pic;
  if (f < files_.size())
    if (auto img = decode_sprite_image(files_[f], (data & 0xffffff) - 0x10))
      pic = std::make_unique<sprite::Picture>(sprite::make_picture(*img));
  const sprite::Picture* r = pic.get();
  pictures_.emplace_back(data, std::move(pic));
  return r;
}

// ---------------------------------------------------------------- actors

Actor make_actor(SpriteBank& bank, int file, std::int32_t clock) {
  Actor a;
  std::span<std::uint8_t> s = a.s;
  w32(s, spr::kFlags, 1);  // visible (the whole dword: 0x39..0x3b cleared)
  w16(s, spr::kX, 0x140);
  w16(s, spr::kY, 0xf0);
  const std::uint32_t base = std::uint32_t(file) << 24;
  std::uint32_t script = base + 0xc;
  if (bank.data32(base + 0xc) == 0x4c495354u) {  // "LIST" directly after the header
    const std::int32_t count = std::int32_t(bank.data32(base + 0x14));
    w32(s, spr::kListCount, count);
    w32(s, spr::kList, std::int32_t(base + 0x18));
    script = base + 0x18 + 4 * std::uint32_t(count);
  }
  w32(s, spr::kScript, std::int32_t(script));
  // the first run sets the picture size and position; the script then starts over
  Room scratch;
  scratch.clock = clock;
  Host host(scratch, bank);
  const bool had_bit = (s[spr::kWinFlags2] & 1) != 0;
  if (a.bson) s[spr::kWinFlags2] |= 1;
  sprite::step(s, host);
  const bool now_bit = (s[spr::kWinFlags2] & 1) != 0;
  if (!a.bson && now_bit) a.bson = true;
  else if (a.bson && !now_bit) a.bson = false;
  else if (!had_bit) s[spr::kWinFlags2] &= 0xfe;
  w32(s, spr::kScript, std::int32_t(script));
  w32(s, spr::kFlags, 1);
  w32(s, spr::kFrame, 0);
  w32(s, spr::kListIndex, -1);
  w32(s, spr::kWake, clock);
  w32(s, spr::kFrameCount, 0);
  w16(s, spr::kShownW, 0);
  w16(s, spr::kShownH, 0);
  return a;
}

void move_to(Actor& a, int x, int y) {
  std::span<std::uint8_t> s = a.s;
  if (x < 1 || y < 1) {
    x = 0x140;
    y = 0xf0;
  }
  const std::size_t at = (s[spr::kFlags] & spr::kSecondary) ? spr::kSecX : spr::kX;
  w16(s, at, x + shown(s, spr::kHotX));
  w16(s, at + 2, y + shown(s, spr::kHotY));
  if (s[spr::kFlags] & spr::kScaled) {
    w16(s, spr::kShownW, shown(s, spr::kFrameW));
    w16(s, spr::kShownH, shown(s, spr::kFrameH));
    a.depth = -(r16(s, spr::kHotY) + r16(s, spr::kY));
  }
}

void set_size(Actor& a, int size) {
  std::span<std::uint8_t> s = a.s;
  if (size < 1 || size > 0xff) {
    s[spr::kFlags] &= ~spr::kScaled;
  } else {
    w32(s, spr::kScale, size);
    s[spr::kFlags] |= spr::kScaled;
  }
  w16(s, spr::kShownW, shown(s, spr::kFrameW));
  w16(s, spr::kShownH, shown(s, spr::kFrameH));
}

void start_animation(SpriteBank& bank, Actor& a, int index) {
  std::span<std::uint8_t> s = a.s;
  w32(s, spr::kFrameCount, 0);
  const std::uint32_t table = std::uint32_t(r32(s, spr::kList));
  if (index < 0 || index >= r32(s, spr::kListCount) || bank.data32(table + 4 * std::uint32_t(index)) == 0 ||
      r32(s, spr::kListIndex) == index)
    return;
  s[spr::kFlags] &= 0xdb;
  if (!(s[spr::kFlags] & spr::kSecondary)) {
    w16(s, spr::kX, r16(s, spr::kX) - shown(s, spr::kHotX));
    w16(s, spr::kY, r16(s, spr::kY) - shown(s, spr::kHotY));
  } else {
    w16(s, spr::kSecX, r16(s, spr::kSecX) - shown(s, spr::kHotX));
    w16(s, spr::kSecY, r16(s, spr::kSecY) - shown(s, spr::kHotY));
    w16(s, spr::kX, r16(s, spr::kX) - shown(s, spr::kMarkHotX));
    w16(s, spr::kY, r16(s, spr::kY) - shown(s, spr::kMarkHotY));
  }
  w16(s, spr::kHotX, 0);
  w16(s, spr::kHotY, 0);
  a.anim_started = true;  // 0x24f2f: the owner's position is the sprite's (+0x50, +0x52; no hotspot now)
  a.anim_x = r16(s, spr::kX);
  a.anim_y = r16(s, spr::kY);
  w32(s, spr::kListIndex, index);
  w32(s, spr::kScript, std::int32_t(table - 0xc + bank.data32(table + 4 * std::uint32_t(index))));
}

void hide(Actor& a) {
  a.s[spr::kFlags] &= 0xfe;
  w32(a.s, spr::kListIndex, -1);
  a.retained.clear();
  a.retained_first = 0;
  a.retained_last = 0;
}

// ---------------------------------------------------------------- the screen

namespace {

// The walking part of 0x2678a: one step along the path each time the sprite shows a new picture.
void walk_step(Room& room, SpriteBank& bank, Actor& a, Host& host) {
  host.current = &a;
  Path& p = *a.path;
  std::span<std::uint8_t> s = a.s;
  const PathPoint& to = p.points[std::size_t(p.index)];
  const int dx = std::abs(to.x - p.x), dy = std::abs(to.y - p.y);
  const int factor = r32(s, spr::kScale) < 0x96 ? 8 : 10;
  int step_x, step_y;
  if (dx < dy) {
    step_y = std::max(1, r16(s, spr::kShownW) / factor);
    step_x = dx * step_y / dy;
  } else if (dx == 0) {
    step_x = step_y = 0;
  } else {
    step_x = std::max(1, r16(s, spr::kShownW) / factor);
    step_y = dy * step_x / dx;
  }
  if (to.x < p.x) step_x = -step_x;
  if (to.y < p.y) step_y = -step_y;
  if (p.index != 0) {
    const PathPoint& from = p.points[std::size_t(p.index - 1)];
    const int sx = to.x - from.x, sy = to.y - from.y;
    if (sx != 0 || sy != 0) {
      if (std::abs(sy) < std::abs(sx)) {
        p.x = std::int16_t(p.x + step_x);
        p.y = std::int16_t(sy * std::abs(p.x - from.x) / std::abs(sx) + from.y);
      } else {
        p.y = std::int16_t(p.y + step_y);
        p.x = std::int16_t(sx * std::abs(p.y - from.y) / std::abs(sy) + from.x);
      }
    }
  }
  if (step_x < 0) { if (p.x < to.x) p.x = std::int16_t(to.x); }
  else if (step_x > 0 && to.x < p.x) p.x = std::int16_t(to.x);
  if (step_y < 0) { if (p.y < to.y) p.y = std::int16_t(to.y); }
  else if (step_y > 0 && to.y < p.y) p.y = std::int16_t(to.y);
  // size: interpolated between the points
  if (p.index == 0) {
    w32(s, spr::kScale, to.size);
  } else {
    const PathPoint& from = p.points[std::size_t(p.index - 1)];
    const int l2 = (to.x - from.x) * (to.x - from.x) + (to.y - from.y) * (to.y - from.y);
    const int ds = to.size - from.size;
    const int rx = p.x - from.x, ry = p.y - from.y;
    const int len = int(std::sqrt(double(l2)));
    int d = 0;
    if (ds != 0 && len != 0)
      d = int((long double)(double(ds) * std::sqrt(double(rx * rx + ry * ry))) / (long double)std::sqrt(double(l2)));
    w32(s, spr::kScale, d + from.size);
  }
  w16(s, spr::kShownW, shown(s, spr::kFrameW));
  w16(s, spr::kShownH, shown(s, spr::kFrameH));
  a.depth = -(p.y + shown(s, spr::kHotY));
  // near the screen edge the walker jumps to the point
  const int half = r16(s, spr::kShownW) / 2;
  if ((p.x - half < 0 || 640 <= half + p.x || p.y - r16(s, spr::kShownH) < 0) &&
      ((0x140 < p.x && p.x < to.x) || (p.x < 0x140 && to.x < p.x))) {
    p.x = std::int16_t(to.x);
    p.y = std::int16_t(to.y);
  }
  if (p.index > 0) a.last_region = p.points[std::size_t(p.index - 1)].region;
  w16(s, spr::kX, shown(s, spr::kHotX) + p.x);
  w16(s, spr::kY, shown(s, spr::kHotY) + p.y);
  if (r16(s, spr::kX) - r16(s, spr::kShownW) / 2 < 0) w16(s, spr::kX, r16(s, spr::kShownW) / 2);
  if (r16(s, spr::kY) - r16(s, spr::kShownH) < 0) w16(s, spr::kY, r16(s, spr::kShownH));
  a.stepped = true;  // (0x24f2f puts the owner there; the owner's region, +0xc4, is forgotten)
  if (p.y == to.y && p.x == to.x) {
    ++p.index;
    if (p.index < int(p.points.size())) {
      const int frames = r32(s, spr::kFrameCount);
      const int anim = p.mode * 12 + p.points[std::size_t(p.index)].direction;
      if (r32(s, spr::kListIndex) != anim) {
        start_animation(bank, a, anim);
        for (int k = frames - 1; k > 0; --k) sprite::step(s, host);  // keeps the walk cycle's phase
      }
    } else {
      a.arrived = p.notify;  // arrived: the walk's callback (0xa9237) is due
      a.path.reset();
    }
  }
}

// Object position and width follow the sprite (0x24f2f writes them into the object).
void follow(Actor& a) {
  std::span<std::uint8_t> s = a.s;
  a.obj_x = r16(s, spr::kX) - shown(s, spr::kHotX);
  a.obj_y = r16(s, spr::kY) - shown(s, spr::kHotY);
  a.width = r16(s, spr::kShownW);
  a.height = r16(s, spr::kShownH);
}

void clear_retained(Actor& a) {
  a.retained.clear();
  a.retained_first = 0;
  a.retained_last = 0;
}

void draw_into_retained(std::vector<std::uint8_t>& buf, std::span<std::uint8_t> s, SpriteBank& bank) {
  sprite::Canvas c;
  c.pixels = std::move(buf);
  sprite::draw_sprite(c, s, bank);
  buf = std::move(c.pixels);
}

void step_actor(Actor& a, Host& host, SpriteBank& bank) {
  host.current = &a;
  const bool had_bit = (a.s[spr::kWinFlags2] & 1) != 0;
  if (a.bson) a.s[spr::kWinFlags2] |= 1;
  sprite::step(a.s, host);
  const bool now_bit = (a.s[spr::kWinFlags2] & 1) != 0;
  if (!a.bson && now_bit) a.bson = true;
  else if (a.bson && !now_bit) a.bson = false;
  else if (!had_bit) a.s[spr::kWinFlags2] &= 0xfe;

  const std::uint8_t flags = a.s[spr::kFlags];
  const std::uint32_t frame = std::uint32_t(r32(a.s, spr::kFrame));
  if (a.bson || (a.s[spr::kWinFlags2] & 1)) {
    clear_retained(a);
    return;
  }
  if (!(flags & spr::kVisible) || frame == 0 || (flags & (spr::kScaled | spr::kSecondary))) return;
  const int cur_x = r16(a.s, spr::kX), cur_y = r16(a.s, spr::kY);
  const int cur_w = r16(a.s, spr::kShownW), cur_h = r16(a.s, spr::kShownH);
  if (a.retained_first == 0) {
    a.retained_first = frame;
    a.retained_last = frame;
    a.retained_x = cur_x;
    a.retained_y = cur_y;
    a.retained_w = cur_w;
    a.retained_h = cur_h;
  } else if (frame != a.retained_last || cur_x != a.retained_x || cur_y != a.retained_y) {
    if (a.retained.empty()) {
      a.retained.assign(640 * 480, 0x0d);
      std::vector<std::uint8_t> first_s = a.s;
      w16(first_s, spr::kX, a.retained_x);
      w16(first_s, spr::kY, a.retained_y);
      w16(first_s, spr::kShownW, a.retained_w);
      w16(first_s, spr::kShownH, a.retained_h);
      w32(first_s, spr::kFrame, std::int32_t(a.retained_first));
      draw_into_retained(a.retained, first_s, bank);
    }
    draw_into_retained(a.retained, a.s, bank);
    a.retained_last = frame;
    a.retained_x = cur_x;
    a.retained_y = cur_y;
  }
}

}  // namespace

void settle(Room& room, SpriteBank& bank, Actor& a) {
  SoundPlayer* const sounds = room.sounds;
  room.sounds = nullptr;  // (no sounds: it already happened)
  Host host(room, bank);
  for (int k = 0; k < 1000 && !(a.s[spr::kFlags] & spr::kStopped); ++k) {
    a.s[spr::kFlags] &= ~spr::kWaiting;
    step_actor(a, host, bank);
  }
  room.sounds = sounds;
}

void update(Room& room, SpriteBank& bank) {
  Host host(room, bank);
  // 0x2678a: a shift key held (BIOS flags & 3) hurries walkers: their script runs every tick, waiting
  // or not; every 0x41st tick is a normal one
  bool hurry = room.hurry;
  if (!hurry) room.hurry_ticks = 0;
  else if (++room.hurry_ticks > 0x40) {
    room.hurry_ticks = 0;
    hurry = false;
  }
  // The tick reaches the sprites' windows through the parent's child list (WindowDispatchEvent 0x1aab0:
  // first child, then siblings), and a new window is linked in front (0x1ae45): the newest sprite steps
  // first. (It matters: each sprite's RGBP sets the whole palette, the last one stepped wins.)
  for (std::size_t k = room.actors.size(); k-- > 0;) {
    Actor& a = room.actors[k];
    std::uint8_t& flags = a.s[spr::kFlags];
    if (!(flags & spr::kVisible)) clear_retained(a);
    if (hurry && a.path) {
      step_actor(a, host, bank);
      a.s[spr::kWinFlags] |= 4;
    } else if (!(flags & spr::kStopped) && (flags & spr::kVisible)) {
      if (!(flags & spr::kWaiting)) {
        step_actor(a, host, bank);
      } else if (r32(a.s, spr::kWake) <= room.clock) {
        flags &= ~spr::kWaiting;
        step_actor(a, host, bank);
      }
    }
    if (a.path && r16(a.s, spr::kShownW) != 0 && r16(a.s, spr::kShownH) != 0 && (flags & spr::kVisible) &&
        (a.s[spr::kWinFlags] & 4))
      walk_step(room, bank, a, host);
    if (a.object >= 0) follow(a);
    if (!room.screen_text.empty() && (a.s[spr::kWinFlags] & 0x1c) && (flags & spr::kVisible)) {
      // its window is drawn again: its box over the text in the screen buffer is painted anew
      const int w = r16(a.s, spr::kShownW), h = r16(a.s, spr::kShownH);
      const int x0 = std::max(0, r16(a.s, spr::kX) - w / 2), y0 = std::max(0, r16(a.s, spr::kY) - h);
      const int x1 = std::min(640, r16(a.s, spr::kX) - w / 2 + w), y1 = std::min(480, int(r16(a.s, spr::kY)));
      for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) room.screen_text[std::size_t(y) * 640 + std::size_t(x)] = -1;
    }
    a.s[spr::kWinFlags] &= 0xc1;  // drawn: the window manager clears these after drawing
  }
}

void draw_actor(sprite::Canvas& canvas, Actor& actor, SpriteBank& bank) {
  Actor* a = &actor;
  if (!a->custom.empty()) {
    if (!(a->s[spr::kFlags] & spr::kVisible)) return;
    const int w = a->custom_w, h = a->custom_h;
    const int x0 = r16(a->s, spr::kX) - w / 2, y0 = r16(a->s, spr::kY) - h;
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x) {
        const std::uint8_t v = a->custom[std::size_t(y) * std::size_t(w) + std::size_t(x)];
        const int tx = x0 + x, ty = y0 + y;
        if (v != 0x0d && tx >= 0 && tx < canvas.width && ty >= 0 && ty < canvas.height)
          canvas.put(tx, ty, v);
      }
    return;
  }
  const std::uint8_t flags = a->s[spr::kFlags];
  if (!(flags & spr::kVisible)) {
    clear_retained(*a);
    return;
  }
  if (!a->retained.empty() && !a->bson && !(flags & (spr::kScaled | spr::kSecondary)) &&
      !(a->s[spr::kWinFlags2] & 1) && a->retained.size() == canvas.pixels.size()) {
    for (std::size_t i = 0; i < a->retained.size(); ++i)
      if (a->retained[i] != 0x0d) canvas.put(int(i) % canvas.width, int(i) / canvas.width, a->retained[i]);
    return;
  }
  sprite::draw_sprite(canvas, a->s, bank);
}

void draw(Room& room, SpriteBank& bank, sprite::Canvas& canvas, sprite::Layers* layers) {
  std::copy(room.background.begin(), room.background.end(), canvas.pixels.begin());
  std::vector<Actor*> order;
  for (Actor& a : room.actors) order.push_back(&a);
  std::stable_sort(order.begin(), order.end(), [](const Actor* x, const Actor* y) { return x->depth > y->depth; });
  bool overlay_done = !room.overlay;
  for (Actor* a : order) {
    if (!overlay_done && a->depth < room.overlay_depth) {
      room.overlay(canvas);
      overlay_done = true;
    }
    if (layers && a->timing_only) continue;
    if (layers && a->transport && layers->scaled.size() < 254) {
      const int x = r16(a->s, spr::kX), y = r16(a->s, spr::kY);
      const int w = a->custom_w, h = a->custom_h;
      // Queue the intact sprite in depth order. Prefer its full artwork if
      // scaling is enabled, with the captured composite for multipart actors.
      sprite::ScaledPicture s{{w,h,a->custom}, (x-w/2)*512, (y-h)*512, 256,
                              0,0,640,480, a->transport->sample(room.clock, x+3*y)};
      const auto flags = a->s[spr::kFlags];
      const int scale = r32(a->s, spr::kScale);
      if (canvas.scaled && (flags & spr::kScaled) && !(flags & spr::kSecondary) && scale > 0 && scale < 256) {
        if (const auto* image = bank.picture(r32(a->s, spr::kFrame))) {
          s.image = *image;
          s.scale = scale;
          s.x = x*512-image->width*scale;
          s.y = y*512-image->height*scale*2;
        }
      }
      layers->scaled.push_back(std::move(s));
      canvas.plane_base += 256;
      continue;
    }
    draw_actor(canvas, *a, bank);
  }
  if (!overlay_done) room.overlay(canvas);
  // Scripted text is painted onto the room's instruments. Keep it above
  // the actors but in their 640x400 away view, before the 480-line UI.
  if (room.screen_text.size() == canvas.pixels.size())
    for (std::size_t i = 0; i < canvas.pixels.size(); ++i)
      if (room.screen_text[i] >= 0) canvas.put(int(i) % canvas.width, int(i) / canvas.width, std::uint8_t(room.screen_text[i]));
  if (layers) layers->interface(canvas);
}

}  // namespace afu::away
