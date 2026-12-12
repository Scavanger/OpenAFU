// SPDX-License-Identifier: GPL-3.0-or-later
// Walking on the away-team screen: the path finder (objects/awaycurs.cpp 0x3f0fd and helpers) and
// starting a walk (0x3c405, 0x24b72). See afu/away/room.h.
#include <cmath>
#include <cstring>

#include "afu/away/room.h"

namespace afu::away {

namespace {

namespace spr = sprite::spr;

std::int16_t r16(std::span<const std::uint8_t> s, std::size_t at) { std::int16_t v; std::memcpy(&v, &s[at], 2); return v; }
std::int32_t r32(std::span<const std::uint8_t> s, std::size_t at) { std::int32_t v; std::memcpy(&v, &s[at], 4); return v; }

std::int32_t shown(std::span<const std::uint8_t> s, std::size_t at) {
  const std::int32_t v = r16(s, at);
  return (s[spr::kFlags] & spr::kScaled) ? (v * r32(s, spr::kScale) + 0x80) >> 8 : v;
}

constexpr int kFar = 999999999;

// 0x3df88: whole-pixel distance.
int distance(int x1, int y1, int x2, int y2) {
  return int(std::sqrt(double((x2 - x1) * (x2 - x1) + (y2 - y1) * (y2 - y1))));
}

// 0x3de46: where segment (x1,y1)-(x2,y2) crosses (rx1,ry1)-(rx2,ry2); (-1, -1) if it does not.
void intersect(int x1, int y1, int x2, int y2, int rx1, int ry1, int rx2, int ry2, int& ix, int& iy) {
  const float den = float((x2 - x1) * (ry2 - ry1) - (rx2 - rx1) * (y2 - y1));
  if (den == 0.0f) {
    ix = iy = -1;
    return;
  }
  const float t = float((long double)((y1 - ry1) * (rx2 - rx1) - (ry2 - ry1) * (x1 - rx1)) / den);
  const float u = float((long double)((y1 - ry1) * (x2 - x1) - (y2 - y1) * (x1 - rx1)) / den);
  if (t < 0.0f || 1.0f < t || u < 0.0f || 1.0f < u) {
    ix = iy = -1;
    return;
  }
  ix = int((long double)x1 + (long double)(x2 - x1) * t);
  iy = int((long double)y1 + (long double)(y2 - y1) * t);
}

// 0x3dcd0: the point of segment (x1,y1)-(x2,y2) nearest to (rx, ry), and its distance.
int nearest_on_segment(int x1, int y1, int x2, int y2, int rx, int ry, int& ix, int& iy) {
  const double t = double((y1 - ry) * (y1 - y2) - (x2 - x1) * (x1 - rx)) /
                   (double((y2 - y1) * (y2 - y1)) + double((x2 - x1) * (x2 - x1)));
  if (0.0 <= t) {
    if (t <= 1.0) {
      ix = int((long double)x1 + (long double)(x2 - x1) * t);
      iy = int((long double)y1 + (long double)(y2 - y1) * t);
    } else {
      ix = x2;
      iy = y2;
    }
  } else {
    ix = x1;
    iy = y1;
  }
  return int(std::sqrt(double((iy - ry) * (iy - ry)) + double((ix - rx) * (ix - rx))));
}

// 0x3dfe5: keeps (x, y) if it is one of the region's vertices, else moves it to the first point
// inside the region found searching outwards 1..10 pixels (even when (x, y) is already inside).
bool snap(int& x, int& y, const Region& r) {
  for (const Vertex& v : r.polygon)
    if (v.x == x && v.y == y) return true;
  for (int d = 1; d <= 10; ++d)
    for (int dx = -d; dx <= d; ++dx)
      for (int dy = -d; dy <= d; ++dy)
        if (contains(r, x + dx, y + dy)) {
          x += dx;
          y += dy;
          return true;
        }
  return false;
}

Region* by_id(Room& room, int id) {
  for (Region& r : room.regions)
    if (r.id == id) return &r;
  return nullptr;
}

// 0x3e100: the nearest point on the edge of a walkable region; returns that region.
Region* nearest_walkable(Room& room, int& x, int& y) {
  Region* best = nullptr;
  int nx = x, ny = y, min = kFar;
  for (Region& r : room.regions) {
    if (r.state != 1) continue;
    const int n = int(r.polygon.size());
    for (int k = 0; k < n; ++k) {
      const Vertex& a = r.polygon[std::size_t(k)];
      const Vertex& b = r.polygon[std::size_t((k + 1) % n)];
      int ix, iy;
      const int d = nearest_on_segment(a.x, a.y, b.x, b.y, x, y, ix, iy);
      if (d < min) {
        nx = ix;
        ny = iy;
        best = &r;
        min = d;
        snap(nx, ny, r);
      }
    }
  }
  x = nx;
  y = ny;
  return best;
}

// The search state (the original keeps it in globals 0x210018..0x210030).
struct Search {
  Room& room;
  const Actor& walker;
  int who;
  std::vector<PathPoint> work, best, partial;
  int best_distance = kFar, best_count = 0;      // complete paths: total length
  int partial_distance = kFar, partial_count = 0;  // paths that get closest to the target

  int total_length(int count) const {
    int sum = 0;
    for (int i = 0; i + 1 < count; ++i)
      sum += distance(work[std::size_t(i)].x, work[std::size_t(i)].y, work[std::size_t(i + 1)].x, work[std::size_t(i + 1)].y);
    return sum;
  }
  void set(int i, const PathPoint& p) {
    if (int(work.size()) <= i) work.resize(std::size_t(i) + 1);
    work[std::size_t(i)] = p;
  }

  // 0x3e2a9: walks round away team members standing between the last point and (x, y).
  int detour(int& count, int x, int y, std::int16_t& region) {
    int added = 0;
    std::vector<const Actor*> others;
    for (const Actor& a : room.actors)
      if (a.crew && &a != &walker && !a.path && (a.s[spr::kFlags] & spr::kVisible)) others.push_back(&a);  // (a member kept on another screen has a hidden picture here)
    for (;;) {
      int min = kFar, nx = 0, ny = 0;
      std::int16_t nregion = region;
      const Actor* closest = nullptr;
      const int lx = work[std::size_t(count - 1)].x, ly = work[std::size_t(count - 1)].y;
      for (const Actor* o : others) {
        const int left = o->obj_x - o->width / 2, right = o->obj_x + o->width / 2;
        if (!(left <= x && x <= right)) continue;
        int ix, iy;
        intersect(lx, ly, x, y, left, o->obj_y, right, o->obj_y, ix, iy);
        if (ix == -1) continue;
        const int d = (ix - lx) * (ix - lx) + (iy - ly) * (iy - ly);
        if (d >= min) continue;
        const int cx = std::abs(x - left) < std::abs(x - right) ? left - 1 : right + 1;
        const int cy = std::abs(o->obj_y - 1 - y) < std::abs(o->obj_y + 1 - y) ? o->obj_y - 1 : o->obj_y + 1;
        if (lx == cx && ly == cy) continue;
        const Region* r = region_at(room.regions, cx, cy, 0);
        if (!r || r->state != 1) continue;
        min = d;
        nx = cx;
        ny = cy;
        nregion = std::int16_t(std::int8_t(r->id));
        closest = o;
      }
      if (min == kFar) break;
      std::erase(others, closest);
      if (work[std::size_t(count - 1)].x != nx || work[std::size_t(count - 1)].y != ny) {
        PathPoint p;
        p.region = nregion;
        p.x = nx;
        p.y = ny;
        set(count, p);
        region = nregion;
        ++count;
        ++added;
      }
    }
    if (int(work.size()) <= count) work.resize(std::size_t(count) + 1);
    work[std::size_t(count)].region = region;
    return added;
  }

  // 0x3e65c: appends (x, y) unless it is the last point already; returns the points added.
  int append(int& count, int x, int y, std::int16_t region) {
    if (count < 2 || work[std::size_t(count - 1)].x != x || work[std::size_t(count - 1)].y != y) {
      const int old = count;
      int added = detour(count, x, y, region);
      PathPoint p;
      p.region = region;
      p.x = x;
      p.y = y;
      set(count, p);
      ++count;
      ++added;
      for (int i = std::max(old - 1, 1); i < count; ++i)
        work[std::size_t(i)].direction = std::int16_t(std::int8_t(
            direction(work[std::size_t(i - 1)].x, work[std::size_t(i - 1)].y, work[std::size_t(i)].x, work[std::size_t(i)].y)));
      return added;
    }
    work[std::size_t(count - 1)].region = region;
    return 0;
  }

  void keep_best(int count) {
    const int sum = total_length(count);
    if (sum < best_distance) {
      best_distance = sum;
      best_count = count;
      best.assign(work.begin(), work.begin() + count);
    }
  }
  void keep_partial(int count, int d) {
    if (d < partial_distance) {
      partial_count = count;
      partial_distance = d;
      partial.assign(work.begin(), work.begin() + count);
    }
  }

  // Where to cross the edge (p1, p2) heading from the last point to (x, y).
  void crossing(int count, const Vertex& p1, const Vertex& p2, int x, int y, int& ix, int& iy) {
    const int lx = work[std::size_t(count - 1)].x, ly = work[std::size_t(count - 1)].y;
    intersect(lx, ly, x, y, p1.x, p1.y, p2.x, p2.y, ix, iy);
    if (ix < 0 || iy < 0) {
      if (distance(lx, ly, p1.x, p1.y) + distance(p1.x, p1.y, x, y) < distance(lx, ly, p2.x, p2.y) + distance(p2.x, p2.y, x, y)) {
        ix = p1.x;
        iy = p1.y;
      } else {
        ix = p2.x;
        iy = p2.y;
      }
    }
  }

  // 0x3e793: depth-first search from region `r` towards region `dest`.
  bool search(Region& r, const Region& dest, int depth, int& count, int x, int y) {
    int added = 0;
    const int n = int(r.polygon.size());
    if (r.id == dest.id) {
      if (!(dest.state & 1)) return false;
      added = append(count, x, y, std::int16_t(std::int8_t(dest.id)));
      keep_best(count);
      count -= added;
      return true;
    }
    for (const Region::Link& l : r.links) {
      if (l.region != dest.id) continue;
      const Vertex& p1 = r.polygon[std::size_t(l.edge)];
      const Vertex& p2 = r.polygon[std::size_t((l.edge + 1) % n)];
      int ix, iy;
      const int lx = work[std::size_t(count - 1)].x, ly = work[std::size_t(count - 1)].y;
      intersect(lx, ly, x, y, p1.x, p1.y, p2.x, p2.y, ix, iy);
      if (ix < 0 || iy < 0) {
        crossing(count, p1, p2, x, y, ix, iy);
        added += append(count, ix, iy, std::int16_t(std::int8_t(dest.id)));
      }
      added += append(count, x, y, std::int16_t(std::int8_t(dest.id)));
      keep_best(count);
      count -= added;
      return true;
    }
    for (const Region::Link& l : r.links) {
      Region* next = by_id(room, l.region);
      if (!next || next->visited != 0) continue;
      const Vertex& p1 = r.polygon[std::size_t(l.edge)];
      const Vertex& p2 = r.polygon[std::size_t((l.edge + 1) % n)];
      int ix, iy;
      crossing(count, p1, p2, x, y, ix, iy);
      snap(ix, iy, *next);
      if (!(next->state & 1)) continue;
      r.visited = std::uint8_t(depth + 1);
      added = append(count, ix, iy, std::int16_t(l.region));
      keep_partial(count, distance(ix, iy, x, y));
      search(*next, dest, depth + 1, count, x, y);
      count -= added;
      r.visited = 0;
    }
    bool found = false;
    for (const Vertex& v : r.polygon) {
      const int d = distance(v.x, v.y, x, y);
      if (d >= partial_distance) continue;
      partial_distance = d;
      partial.assign(work.begin(), work.begin() + count);
      partial_count = count;
      int px = v.x, py = v.y;
      if (snap(px, py, r)) {
        found = true;
        PathPoint p;
        p.x = px;
        p.y = py;
        p.region = std::int16_t(std::int8_t(r.id));
        p.direction = std::int16_t(std::int8_t(direction(partial[std::size_t(count - 1)].x, partial[std::size_t(count - 1)].y, px, py)));
        partial.resize(std::size_t(count) + 1);
        partial[std::size_t(count)] = p;
      }
    }
    if (found) ++partial_count;
    return false;
  }
};

}  // namespace

int direction(int x1, int y1, int x2, int y2) {
  const float f = float(x2 - x1);
  int angle;
  if (f == 0.0f) {
    angle = float(y2 - y1) <= 0.0f ? 0 : 0xb4;
  } else {
    const double slope = double((long double)float(y2 - y1) / f);
    const long double a = (long double)std::atan(slope) * 180.0L / 3.141592653589793L;
    angle = int(a) + (f < 0.0f ? 0x10e : 0x5a);
  }
  static const int limits[8] = {22, 68, 113, 158, 203, 248, 292, 338};
  static const int codes[8] = {0, 2, 3, 4, 6, 8, 9, 10};
  for (int i = 0; i < 8; ++i)
    if (angle < limits[i]) return codes[i];
  return 0;
}

std::vector<PathPoint> find_path(Room& room, const Actor& a, int who, int sx, int sy, int dx, int dy) {
  Search s{room, a, who, {}, {}, {}};
  if (room.regions.empty()) return {};
  for (Region& r : room.regions) r.visited = 0;
  Region* src = nullptr;
  if (a.last_region != -1) {
    if (Region* r = by_id(room, a.last_region); r && snap(sx, sy, *r)) src = r;
  }
  if (!src || (who < 0x10 && src->state != 1)) src = const_cast<Region*>(region_at(room.regions, sx, sy, 2));
  if (!src) return {};
  const Region* dest = region_at(room.regions, dx, dy, 0);
  if (!dest) dest = nearest_walkable(room, dx, dy);
  int count = 0;
  PathPoint first;
  first.x = sx;
  first.y = sy;
  first.region = std::int16_t(std::int8_t(src->id));
  first.direction = 6;
  s.set(0, first);
  count = 1;
  if (dest) s.search(*src, *dest, 1, count, dx, dy);
  if (s.best_count == 0) return std::vector<PathPoint>(s.partial.begin(), s.partial.begin() + std::min<std::size_t>(s.partial.size(), std::size_t(s.partial_count)));
  return s.best;
}

bool walk_to(Room& room, SpriteBank& bank, Actor& a, int who, int x, int y, bool notify) {
  std::vector<PathPoint> pts = find_path(room, a, who, a.obj_x, a.obj_y, x, y);
  if (pts.size() < 2) return false;
  if (pts.size() == 2 && pts[0].x == pts[1].x && pts[0].y == pts[1].y) return false;
  // 0x24b72
  Path p;
  std::span<std::uint8_t> s = a.s;
  p.x = std::int16_t(r16(s, spr::kX) - shown(s, spr::kHotX));
  p.y = std::int16_t(r16(s, spr::kY) - shown(s, spr::kHotY));
  p.points = pts;
  p.index = 1;
  p.notify = notify;
  p.points[0].x = p.x;
  p.points[0].y = p.y;
  for (std::size_t k = 0; k < p.points.size(); ++k) {
    if (k == 0) {
      p.points[0].size = std::int16_t(r32(s, spr::kScale));
    } else {
      // the original keeps only the low byte of the size here
      const int size = size_at(room.regions, p.points[k].x, p.points[k].y, 2).value_or(0);
      p.points[k].size = std::int16_t(size & 0xff);
    }
  }
  a.path = std::move(p);
  start_animation(bank, a, a.path->mode * 12 + a.path->points[1].direction);
  return true;
}

void set_path(SpriteBank& bank, Actor& a, std::span<const std::uint8_t> points, int count) {
  if (count < 1 || points.size() < std::size_t(count) * 0x10) return;
  Path p;
  std::span<std::uint8_t> s = a.s;
  p.x = std::int16_t(r16(s, spr::kX) - shown(s, spr::kHotX));
  p.y = std::int16_t(r16(s, spr::kY) - shown(s, spr::kHotY));
  for (int k = 0; k < count; ++k) {
    const std::size_t at = std::size_t(k) * 0x10;
    PathPoint q;
    std::int32_t x, y;
    std::int16_t dir, region, size;
    std::memcpy(&x, &points[at], 4);
    std::memcpy(&y, &points[at + 4], 4);
    std::memcpy(&dir, &points[at + 8], 2);
    std::memcpy(&region, &points[at + 0xa], 2);
    std::memcpy(&size, &points[at + 0xe], 2);
    q.x = x;
    q.y = y;
    q.direction = dir;
    q.region = region;
    q.size = size;
    p.points.push_back(q);
  }
  p.index = 1;
  p.points[0].x = p.x;
  p.points[0].y = p.y;
  a.path = std::move(p);
  // (the original's mode word here is left uninitialised by operator new; walking takes 0)
  start_animation(bank, a, a.path->mode * 12 + (a.path->points.size() > 1 ? a.path->points[1].direction : a.path->points[0].direction));
}

}  // namespace afu::away
