// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/camera.h"

#include <cmath>

#include "afu/space/camera3d.h"
#include "afu/space/math3d.h"

namespace afu::space {

namespace {
constexpr std::uint32_t kCamera = 0x211344, kRequests = 0x211340, kShips = 0x211380, kClock = 0x159554;
constexpr std::uint32_t kCameraMatrix = 0x211e94;
std::uint32_t cam(Mem& m) { return m.r32(m.g(kCamera)); }
std::int32_t clock(Mem& m) { return std::int32_t(m.r32(m.g(kClock))); }
bool zero(float f) { return f == 0.0f || f != f; }  // fcompp/je: equal or unordered
void mask_angles(Mem& m, std::uint32_t c) {
  for (std::uint32_t o : {4u, 8u, 0xcu}) m.w32(c + o, m.r32(c + o) & 0x3fff);
}
// A float vector in a scratch area of the original's memory is not needed: the 3D helpers that
// take memory are given this little local memory instead.
struct Scratch final : Mem {
  Mem& outer;
  std::uint32_t base;
  std::uint8_t bytes[0x40] = {};
  Scratch(Mem& o, std::uint32_t b) : outer(o), base(b) { shift = o.shift; }
  std::uint8_t r8(std::uint32_t a) override { return a - base < sizeof bytes ? bytes[a - base] : outer.r8(a); }
  void w8(std::uint32_t a, std::uint8_t v) override {
    if (a - base < sizeof bytes) bytes[a - base] = v;
    else outer.w8(a, v);
  }
};
constexpr std::uint32_t kScratch = 0xfffff000;  // an address the game never uses
}  // namespace

void pick_camera_request(Mem& m) {
  const std::uint32_t table = m.r32(m.g(kRequests));
  std::uint32_t target = 0;
  std::int32_t best = -1;
  for (std::int32_t i = 0; i < 0x32; ++i) {
    const std::uint32_t e = table + 0x18 * std::uint32_t(i);
    // |due − clock| reads the clock twice, as the original does.
    std::int32_t ad = std::int32_t(m.r32(e + 0x10) - std::uint32_t(clock(m)));
    if (ad > 0)
      ad = std::int32_t(m.r32(e + 0x10) - std::uint32_t(clock(m)));
    else
      ad = -std::int32_t(m.r32(e + 0x10) - std::uint32_t(clock(m)));
    if (ad > 0x4434) m.w32(e + 0x10, std::uint32_t(clock(m)));
    if (std::int32_t(m.r32(e + 0x10)) > clock(m) && best < std::int32_t(m.r32(e + 0xc))) {
      best = std::int32_t(m.r32(e + 0xc));
      target = e;
    }
  }
  if (target == 0 || best == -1) {
    target = table;
    m.w32(target + 0x10, std::uint32_t(clock(m) + 0x369));
    m.w32(target + 4, m.r32(m.r32(m.g(kShips)) + 0xc));
    m.w32(target + 8, 0);
    m.w32(target + 0xc, 1);
    m.w32(target + 0x14, 0);
    m.w32(target, m.r32(m.g(0x167e98)));
  }
  m.w32(cam(m) + 0x28, target);
  if (target) m.w32(cam(m), m.r32(target + 8));
}

void request_camera(Mem& m, std::uint32_t object, std::int32_t view) {
  if (view <= -1 || view >= 0x13 || object == 0 || m.r32(object + 0x24) != 0) return;
  const std::uint32_t table = m.r32(m.g(kRequests));
  if (table != 0) m.w32(table, 0);  // 0x8f5ed: memset(table, 0, 4)
  m.w32(table + 0x10, std::uint32_t(clock(m) + 0x16bc));
  m.w32(table + 4, object);
  m.w32(table + 8, std::uint32_t(view));
  m.w32(table + 0xc, 0xffffff);
  m.w32(table + 0x14, 0);
  m.w32(table, m.r32(m.g(0x167e98) + 4 * std::uint32_t(view)));
}

void push_camera_request(Mem& m, Fallback& fallback, std::uint32_t object, std::int32_t shot, std::int32_t priority) {
  auto now = [&] { return std::int32_t(m.r32(m.g(0x159554))); };
  if (m.r8(m.r32(m.g(0x1896a4)) + 0x75) == 0 || object == 0 || m.r32(object + 0x24) != 0) return;
  if (shot <= -1 || shot >= 0x13) return;
  const std::uint32_t log = m.r32(object + 0x1c);
  if (!(std::int32_t(m.r32(m.g(0x2112e8) + 4 * log)) <= now()) && std::int32_t(m.r32(m.g(0x2112c8) + 4 * log)) < priority) return;
  std::uint32_t slot = 0;
  for (std::int32_t i = 0; i < 0x32; ++i) {
    const std::uint32_t r = m.r32(m.g(kRequests)) + std::uint32_t(i) * 0x18;
    if (!(std::int32_t(m.r32(r + 0x10)) >= now())) {
      slot = r;
      break;
    }
  }
  if (slot == 0) {
    fallback.call(0x27eac, {m.g(0xfc6a1)});  // "Try increasing camera stack size.\n"
    return;
  }
  m.w32(slot + 0x10, std::uint32_t(now() + 0x6d2));
  m.w32(slot + 4, object);
  m.w32(slot + 8, m.r32(m.g(0x167da4) + 4 * std::uint32_t(shot)));
  m.w32(slot + 0xc, std::uint32_t(priority));
  m.w32(slot + 0x14, 0);
  const std::int32_t view = std::int32_t(m.r32(slot + 8));
  m.w32(slot, view <= -1 || view >= 0x13 ? m.r32(m.g(0x167e98)) : m.r32(m.g(0x167e98) + 4 * std::uint32_t(view)));
  m.w32(m.g(0x2112e8) + 4 * log, m.r32(slot + 0x10));
  m.w32(m.g(0x2112c8) + 4 * log, std::uint32_t(priority));
}

std::uint32_t ship_at_camera(Mem& m) {
  const std::uint32_t list = m.r32(m.g(kShips));
  const std::uint32_t n = m.r32(list);
  float cpos[3];
  m.rfv(cam(m) + 0x1c, cpos, 3);
  for (std::uint32_t i = 0; i < n; ++i) {
    const std::uint32_t ship = m.r32(list + 0x10 + 4 * i);
    const float limit = float(double(m.rf(ship + 0x2c)) / 1.5);  // 0xfc6c4
    float pos[3];
    m.rfv(ship + 0x12c, pos, 3);
    if (distance(pos, cpos) < limit) return ship;
  }
  return 0;
}

void free_camera(Mem& m) {
  const std::uint32_t c = cam(m);
  set_camera_position(m, c + 0x1c);
  Scratch s(m, kScratch);
  float v[3];
  const std::uint32_t req = m.r32(c + 0x28);
  if (req == 0) {
    v[0] = -m.rf(c + 0x1c);
    v[1] = m.rf(c + 0x24);
    v[2] = -m.rf(c + 0x20);
  } else {
    const std::uint32_t obj = m.r32(req + 4);
    v[0] = m.rf(obj + 0x12c) - m.rf(c + 0x1c);
    v[1] = m.rf(c + 0x24) - m.rf(obj + 0x134);
    v[2] = m.rf(obj + 0x130) - m.rf(c + 0x20);
  }
  auto tiny = [](float f) { return double(f) < 0.0005 && double(f) > -0.0005; };  // 0xfc6cc, 0xfc6d4
  if (tiny(v[0]) && tiny(v[1]) && tiny(v[2])) v[1] = 1.0f;
  for (int k = 0; k < 3; ++k) s.wf(kScratch + 4 * std::uint32_t(k), v[k]);
  look_along(s, kScratch, m.g(kCameraMatrix));
  angles_of(m, m.g(kCameraMatrix), c + 4, c + 8, c + 0xc);
  set_camera_angles(m, m.r32(c + 4), m.r32(c + 8), m.r32(c + 0xc), false);
  mask_angles(m, c);
  set_camera_position(m, c + 0x1c);
  set_camera_angles(m, m.r32(c + 4), m.r32(c + 8), m.r32(c + 0xc), true);
}

void camera_behind(Mem& m, std::uint32_t obj, std::uint32_t view, float dist) {
  const std::uint32_t c = cam(m);
  float r1[9], r2[9], mat[9];
  rotation_matrix(std::int32_t(view & 0x3fff), -0x170, 0, r1);
  rotation_matrix(std::int32_t(m.r32(obj + 0x150)), std::int32_t(m.r32(obj + 0x154)), std::int32_t(m.r32(obj + 0x158)), r2);
  multiply(mat, r1, r2);
  for (int k = 0; k < 9; ++k) m.wf(m.g(kCameraMatrix) + 4 * std::uint32_t(k), mat[k]);
  float v[3] = {0.0f, 0.0f, -dist}, o[3];
  transform(o, v, mat);
  m.wf(c + 0x1c, m.rf(obj + 0x12c) + o[0]);
  m.wf(c + 0x20, m.rf(obj + 0x130) + o[2]);
  m.wf(c + 0x24, m.rf(obj + 0x134) - o[1]);
  set_camera_position(m, c + 0x1c);
  float fwd[3] = {0.0f, 0.0f, 1.0f}, up[3] = {0.0f, 1.0f, 0.0f}, dir[3], upv[3];
  transform(dir, fwd, mat);
  transform(upv, up, mat);
  Scratch s(m, kScratch);
  for (int k = 0; k < 3; ++k) {
    s.wf(kScratch + 4 * std::uint32_t(k), dir[k]);
    s.wf(kScratch + 0xc + 4 * std::uint32_t(k), upv[k]);
  }
  basis_from(s, kScratch, kScratch + 0xc, m.g(kCameraMatrix));
  angles_of(m, m.g(kCameraMatrix), c + 4, c + 8, c + 0xc);
  mask_angles(m, c);
  set_camera_angles(m, m.r32(c + 4), m.r32(c + 8), m.r32(c + 0xc), false);
}

std::uint8_t camera_chase(Mem& m) {
  const std::uint32_t obj = m.r32(m.r32(cam(m) + 0x28) + 4);
  for (std::uint32_t o : {0x150u, 0x154u, 0x158u}) m.w32(obj + o, m.r32(obj + o) & 0x3fff);
  camera_behind(m, obj, 0, m.rf(m.g(0x167ee4)) * m.rf(obj + 0x2c));
  return 0;
}

std::uint8_t camera_over_shoulder(Mem& m) {
  const std::uint32_t c = cam(m);
  const std::uint32_t obj = m.r32(m.r32(c + 0x28) + 4);
  if (obj == 0) return 1;
  const std::uint32_t target = m.r32(obj + 0x548);
  if (target == 0 || obj == target) return 1;
  if (m.r32(target + 0x110) == 0x4000 || m.r32(obj + 0x110) == 0x4000) return 1;
  const float dist = m.rf(m.g(0x167ee4)) * m.rf(obj + 0x2c);
  float p1[3], p2[3];
  m.rfv(obj + 0x12c, p1, 3);
  m.rfv(target + 0x12c, p2, 3);
  float d[3] = {p2[0] - p1[0], p1[2] - p2[2], p2[1] - p1[1]};
  if (zero(d[0]) && zero(d[1]) && zero(d[2])) d[1] = 1.0f;
  Scratch s(m, kScratch);
  for (int k = 0; k < 3; ++k) s.wf(kScratch + 4 * std::uint32_t(k), d[k]);
  look_along(s, kScratch, m.g(kCameraMatrix));
  angles_of(m, m.g(kCameraMatrix), c + 4, c + 8, c + 0xc);
  set_camera_angles(m, m.r32(c + 4), m.r32(c + 8) + 0x170, m.r32(c + 0xc), false);
  mask_angles(m, c);
  float rot[9];
  rotation_matrix(std::int32_t(m.r32(c + 4)), std::int32_t(m.r32(c + 8) - 0x170), std::int32_t(m.r32(c + 0xc)), rot);
  float v[3] = {0.0f, 0.0f, -dist}, o[3];
  transform(o, v, rot);
  m.wf(c + 0x1c, p1[0] + o[0]);
  m.wf(c + 0x20, p1[1] + o[2]);
  m.wf(c + 0x24, p1[2] - o[1]);
  set_camera_position(m, c + 0x1c);
  return 0;
}

std::uint8_t camera_turned_behind(Mem& m) {
  const std::uint32_t obj = m.r32(m.r32(cam(m) + 0x28) + 4);
  camera_behind(m, obj, m.r32(m.g(0x21133c)), m.rf(m.g(0x167ee4)) * m.rf(obj + 0x2c));
  return 0;
}

std::uint8_t camera_saved_view(Mem& m) {
  const std::uint32_t c = cam(m);
  const std::uint32_t obj = m.r32(m.r32(c + 0x28) + 4);
  float at[3];
  m.rfv(obj + 0x498, at, 3);
  float r1[9], r2[9], mat[9];
  rotation_matrix(0, -0x170, 0, r1);
  rotation_matrix(std::int32_t(m.r32(obj + 0x4a4) & 0x3fff), std::int32_t(m.r32(obj + 0x4a8) & 0x3fff),
                  std::int32_t(m.r32(obj + 0x4ac) & 0x3fff), r2);
  multiply(mat, r1, r2);
  for (int k = 0; k < 9; ++k) m.wf(m.g(kCameraMatrix) + 4 * std::uint32_t(k), mat[k]);
  float v[3] = {0.0f, 0.0f, float(-(double(m.rf(obj + 0x2c)) * m.rd(m.g(0xfc6e0))))}, o[3];
  transform(o, v, mat);
  m.wf(c + 0x1c, at[0] + o[0]);
  m.wf(c + 0x20, at[1] + o[2]);
  m.wf(c + 0x24, at[2] - o[1]);
  set_camera_position(m, c + 0x1c);
  float fwd[3] = {0.0f, 0.0f, 1.0f}, up[3] = {0.0f, 1.0f, 0.0f}, dir[3], upv[3];
  transform(dir, fwd, mat);
  transform(upv, up, mat);
  Scratch s(m, kScratch);
  for (int k = 0; k < 3; ++k) {
    s.wf(kScratch + 4 * std::uint32_t(k), dir[k]);
    s.wf(kScratch + 0xc + 4 * std::uint32_t(k), upv[k]);
  }
  basis_from(s, kScratch, kScratch + 0xc, m.g(kCameraMatrix));
  angles_of(m, m.g(kCameraMatrix), c + 4, c + 8, c + 0xc);
  mask_angles(m, c);
  set_camera_angles(m, m.r32(c + 4), m.r32(c + 8), m.r32(c + 0xc), false);
  return 0;
}

void turn_camera(Mem& m, std::int32_t step) {
  const std::uint32_t due = m.g(0x211318), last = m.g(0x211314), turn = m.g(0x21133c);
  std::int32_t d = std::int32_t(m.r32(due)) - clock(m);
  if (d > 0)
    d = std::int32_t(m.r32(due)) - clock(m);
  else
    d = -(std::int32_t(m.r32(due)) - clock(m));
  if (d > 0x110d) m.w32(due, std::uint32_t(clock(m)));
  if (std::int32_t(m.r32(last)) == step && std::int32_t(m.r32(due)) > clock(m)) return;
  m.w32(turn, (m.r32(turn) + std::uint32_t(step)) & 0x3fff);
  m.w32(due, std::uint32_t(clock(m) + 0x12));
  m.w32(last, std::uint32_t(step));
}

void redraw_panels(Mem& m) {
  const std::uint32_t screens = m.r32(m.g(0x1896a4));
  for (std::uint32_t i = 0; i < 6; ++i) {
    const std::uint32_t p = m.r32(screens + i * 0x10 + 0x18);
    m.w8(p, 1);
    m.w8(p + 0x930, 0);
  }
  m.w32(m.g(0x210e04), 1);
}

void cycle_camera(Mem& m) {
  const std::uint32_t next = m.g(0x211308), ship = m.g(0x21130c), shot = m.g(0x211310);
  if (std::int32_t(m.r32(next)) > clock(m)) {
    std::int32_t d = std::int32_t(m.r32(next)) - clock(m);
    if (d > 0)
      d = std::int32_t(m.r32(next)) - clock(m);
    else
      d = -(std::int32_t(m.r32(next)) - clock(m));
    if (d > 0x110d) m.w32(next, std::uint32_t(clock(m)));
    return;
  }
  m.w32(next, std::uint32_t(clock(m) + 0x48));
  const std::uint32_t ships = m.r32(m.g(kShips));
  std::uint32_t obj = 0, tries = 0;
  do {
    m.w32(ship, m.r32(ship) + 1);
    if (m.r32(ship) >= m.r32(ships)) {
      m.w32(shot, m.r32(shot) + 1);
      if (std::int32_t(m.r32(shot)) > 0x13) m.w32(shot, 0);
      m.w32(ship, 0);
    }
    obj = m.r32(ships + 0x10 + 4 * m.r32(ship));
    if (obj != 0 && m.r32(obj + 0x24) != 0) obj = 0;
    ++tries;
  } while (obj == 0 && tries <= m.r32(ships));
  if (obj != 0) request_camera(m, obj, std::int32_t(m.r32(shot)));
}

void camera_above_ships(Mem& m) {
  const std::uint32_t c = cam(m);
  const std::uint32_t ships = m.r32(m.g(kShips));
  if (m.r32(ships) <= 1) {
    const std::uint32_t s = m.r32(ships + 0xc);
    m.w32(c + 0x1c, m.r32(s + 0x12c));
    m.w32(c + 0x20, m.r32(s + 0x130));
    m.wf(c + 0x24, float(double(m.rf(s + 0x2c)) * double(m.rf(m.g(0xfc708))) + double(m.rf(s + 0x134))));
    return;
  }
  const std::uint32_t first = m.r32(ships + 0x10);
  float lo[3], hi[3];
  m.rfv(first + 0x12c, lo, 3);
  m.rfv(first + 0x12c, hi, 3);
  for (std::uint32_t i = 1; i < m.r32(ships); ++i) {
    float p[3];
    m.rfv(m.r32(ships + 0x10 + 4 * i) + 0x12c, p, 3);
    for (int k = 0; k < 3; ++k)
      if (!(p[k] >= lo[k])) lo[k] = p[k];
    for (int k = 0; k < 3; ++k)
      if (p[k] > hi[k]) hi[k] = p[k];
  }
  const float half = m.rf(m.g(0xfc700));
  const float hx = float((double(hi[0]) - double(lo[0])) * double(half));
  const float hy = float((double(hi[1]) - double(lo[1])) * double(half));
  float h = hx > hy ? hx : hy;
  h = float(double(h) * double(m.rf(m.g(0xfc704))));
  m.wf(c + 0x1c, float(double(hx) + double(lo[0])));
  m.wf(c + 0x20, float(double(hy) + double(lo[1])));
  m.wf(c + 0x24, float(double(h) + double(hi[2])));
}

namespace {
// The camera turned along d (game axes) as 90537 / 907ae do it (b94d0, b77d0, b79a8, b94d8, masks).
void camera_along(Mem& m, const float* d) {
  const std::uint32_t c = cam(m);
  Scratch s(m, kScratch);
  for (int k = 0; k < 3; ++k) s.wf(kScratch + 4 * std::uint32_t(k), d[k]);
  look_along(s, kScratch, m.g(kCameraMatrix));
  angles_of(m, m.g(kCameraMatrix), c + 4, c + 8, c + 0xc);
  set_camera_angles(m, m.r32(c + 4), m.r32(c + 8), m.r32(c + 0xc), false);
  mask_angles(m, c);
}
}  // namespace

std::uint8_t camera_look_at_point(Mem& m) {
  const std::uint32_t obj = m.r32(m.r32(cam(m) + 0x28) + 4);
  if (m.r8(obj + 0x1c4) == 0) return 1;
  set_camera_position(m, obj + 0x1b8);
  const float p[3] = {m.rf(m.g(0x211f2c)), m.rf(m.g(0x211f34)), -m.rf(m.g(0x211f30))};  // b968c
  const std::uint32_t src = m.r32(obj + 0xc4);
  const float t[3] = {m.rf(src), m.rf(src + 8), -m.rf(src + 4)};  // bb638
  float d[3] = {t[0] - p[0], p[2] - t[2], t[1] - p[1]};
  if (zero(d[0]) && zero(d[1]) && zero(d[2])) d[1] = 1.0f;
  camera_along(m, d);
  if (!(length(d) >= m.rf(m.g(0xfc6e8)))) {
    Scratch s(m, kScratch);
    for (int k = 0; k < 3; ++k) s.wf(kScratch + 4 * std::uint32_t(k), t[k]);
    set_camera_position(s, kScratch);
  }
  return 0;
}

std::uint8_t camera_fly_in(Mem& m) {
  const std::uint32_t c = cam(m);
  const std::uint32_t obj = m.r32(m.r32(c + 0x28) + 4);
  const std::uint32_t flag = m.r32(c + 0x28) + 0x14;
  const std::uint32_t count = m.g(0x211320), last = m.g(0x21131c);
  auto dist = [&] {
    float a[3], b[3];
    m.rfv(c + 0x1c, a, 3);
    m.rfv(obj + 0x12c, b, 3);
    return distance(a, b);
  };
  if (m.r32(flag) == 0) {
    m.w32(flag, 1);
    m.w32(count, 0);
    camera_above_ships(m);
    m.wf(last, dist());
  }
  const float now = dist();
  if (now > m.rf(last) || !(double(now) >= m.rd(m.g(0xfc6ec)))) {
    m.w32(flag, 0);
    request_camera(m, m.r32(m.r32(m.g(kShips)) + 0xc), 0x10);
    return m.r32(flag) == 0 ? 1 : 0;
  }
  m.wf(last, now);
  set_camera_position(m, c + 0x1c);
  float d[3] = {m.rf(obj + 0x12c) - m.rf(c + 0x1c), m.rf(c + 0x24) - m.rf(obj + 0x134),
                m.rf(obj + 0x130) - m.rf(c + 0x20)};
  if (zero(d[0]) && zero(d[1]) && zero(d[2])) d[1] = 1.0f;
  camera_along(m, d);
  m.w32(count, m.r32(count) + 1);
  const std::int32_t n = std::int32_t(m.r32(count));
  if (n < 300) {
    float speed = length(d);
    const std::uint32_t k = n > 0xc8 ? 0xfc6f4 : (n > 0x64 ? 0xfc6f8 : 0xfc6fc);
    speed = float(double(speed) * double(m.rf(m.g(k))));
    vector_along(d, speed, std::int32_t(m.r32(c + 4)), std::int32_t(m.r32(c + 8)));
    m.wf(c + 0x1c, float(double(m.rf(c + 0x1c)) + double(d[0])));
    m.wf(c + 0x20, float(double(m.rf(c + 0x20)) + double(d[1])));
    m.wf(c + 0x24, float(double(m.rf(c + 0x24)) + double(d[2])));
  } else {
    m.w32(flag, 0);
  }
  return m.r32(flag) == 0 ? 1 : 0;
}

std::uint8_t camera_top_view(Mem& m) {
  const std::uint32_t c = cam(m);
  const std::uint32_t flag = m.r32(c + 0x28) + 0x14;
  camera_above_ships(m);
  set_camera_position(m, c + 0x1c);
  m.w32(flag, 1);
  Scratch s(m, kScratch);
  const float fwd[3] = {0.0f, 1.0f, 0.0f}, up[3] = {0.0f, 0.0f, -1.0f};
  for (int k = 0; k < 3; ++k) {
    s.wf(kScratch + 4 * std::uint32_t(k), fwd[k]);
    s.wf(kScratch + 0xc + 4 * std::uint32_t(k), up[k]);
  }
  basis_from(s, kScratch, kScratch + 0xc, m.g(kCameraMatrix));
  angles_of(m, m.g(kCameraMatrix), c + 4, c + 8, c + 0xc);
  set_camera_angles(m, m.r32(c + 4), m.r32(c + 8), m.r32(c + 0xc), false);
  mask_angles(m, c);
  return m.r32(flag) == 0 ? 1 : 0;
}

std::uint8_t camera_saved_view_request(Mem& m) {
  const std::uint32_t obj = m.r32(m.r32(cam(m) + 0x28) + 4);
  camera_saved_view(m);
  const std::uint32_t table = m.r32(m.g(kRequests));
  if (table != 0) m.w32(table, 0);  // 0x8f5ed
  m.w32(table + 0x10, std::uint32_t(clock(m) + 0x16bc));
  m.w32(table + 4, obj);
  m.w32(table + 8, 0x10);
  m.w32(table + 0xc, 0xffffff);
  m.w32(table + 0x14, 0);
  m.w32(table, m.r32(m.g(0x167ed8)));
  return 0;
}

void camera_beside(Mem& m, std::uint32_t obj, std::uint32_t turn, float dist, bool mirror) {
  const std::uint32_t c = cam(m);
  float r1[9], r2[9], mat[9];
  rotation_matrix(0, 0, std::int32_t(turn & 0x3fff), r1);
  rotation_matrix(std::int32_t(m.r32(obj + 0x150)), std::int32_t(m.r32(obj + 0x154)), std::int32_t(m.r32(obj + 0x158)), r2);
  multiply(mat, r1, r2);
  for (int k = 0; k < 9; ++k) m.wf(m.g(kCameraMatrix) + 4 * std::uint32_t(k), mat[k]);
  float v[3] = {0.0f, -dist, 0.0f}, o[3];
  transform(o, v, mat);
  m.wf(c + 0x1c, m.rf(obj + 0x12c) + o[0]);
  m.wf(c + 0x20, m.rf(obj + 0x130) + o[2]);
  m.wf(c + 0x24, m.rf(obj + 0x134) - o[1]);
  set_camera_position(m, c + 0x1c);
  float fwd[3] = {0.0f, 1.0f, 0.0f}, side[3] = {mirror ? -1.0f : 1.0f, 0.0f, 0.0f}, dir[3], sv[3];
  transform(dir, fwd, mat);
  transform(sv, side, mat);
  Scratch s(m, kScratch);
  for (int k = 0; k < 3; ++k) {
    s.wf(kScratch + 4 * std::uint32_t(k), dir[k]);
    s.wf(kScratch + 0xc + 4 * std::uint32_t(k), sv[k]);
  }
  basis_from(s, kScratch, kScratch + 0xc, m.g(kCameraMatrix));
  angles_of(m, m.g(kCameraMatrix), c + 4, c + 8, c + 0xc);
  mask_angles(m, c);
  set_camera_angles(m, m.r32(c + 4), m.r32(c + 8), m.r32(c + 0xc), false);
}

namespace {
std::uint32_t masked_camera_object(Mem& m) {
  const std::uint32_t obj = m.r32(m.r32(cam(m) + 0x28) + 4);
  for (std::uint32_t o : {0x150u, 0x154u, 0x158u}) m.w32(obj + o, m.r32(obj + o) & 0x3fff);
  return obj;
}
}  // namespace

std::uint8_t camera_beside_mode(Mem& m, std::uint32_t turn, bool mirror) {
  const std::uint32_t obj = masked_camera_object(m);
  camera_beside(m, obj, turn, m.rf(m.g(0x167ee4)) * m.rf(obj + 0x2c), mirror);
  return 0;
}

std::uint8_t camera_circle(Mem& m, bool behind) {
  const std::uint32_t obj = masked_camera_object(m);
  const std::uint32_t flag = m.r32(cam(m) + 0x28) + 0x14;
  const std::uint32_t turn = m.g(behind ? 0x211334 : 0x211324), count = m.g(behind ? 0x211338 : 0x211328),
                      dist = m.g(behind ? 0x211330 : 0x21132c);
  if (m.r32(flag) == 0) {
    m.w32(count, 0);
    m.w32(flag, 1);
    m.wf(dist, m.rf(m.g(0x167ee4)) * m.rf(obj + 0x2c));
    m.w32(turn, 0);
  } else {
    m.w32(turn, m.r32(turn) + 0x100);
    m.w32(count, m.r32(count) + 1);
    if (std::int32_t(m.r32(count)) > 0x3e) m.w32(flag, 0);
  }
  if (behind)
    camera_behind(m, obj, m.r32(turn), m.rf(dist));
  else
    camera_beside(m, obj, m.r32(turn), m.rf(dist), false);
  return m.r32(flag) == 0 ? 1 : 0;
}

std::uint8_t camera_hold(Mem& m) {
  const std::uint32_t c = cam(m);
  set_camera_position(m, c + 0x1c);
  set_camera_angles(m, m.r32(c + 4), m.r32(c + 8), m.r32(c + 0xc), true);
  return 0;
}

std::uint8_t camera_front(Mem& m) {
  const std::uint32_t obj = masked_camera_object(m);
  camera_behind(m, obj, 0, -(m.rf(obj + 0x2c) * m.rf(m.g(0xfc6dc))));
  return 0;
}

void update_camera(Mem& m, Fallback& fallback) {
  const std::uint32_t c = cam(m);
  const std::uint32_t req = m.r32(c + 0x28);
  const bool locked = m.r8(m.r32(m.g(0x1896a4)) + 0x75) != 0;
  if (req == 0) {
    if (!locked) free_camera(m);
    else request_camera(m, m.r32(m.r32(m.g(kShips)) + 0xc), 0);
    pick_camera_request(m);
    return;
  }
  const std::uint32_t mode = m.r32(req);
  if (mode == 0) {
    pick_camera_request(m);
    return;
  }
  switch (mode - m.shift) {
    case 0x8fef1: camera_chase(m); break;
    case 0x90eaa: camera_over_shoulder(m); break;
    case 0x8fc4d: free_camera(m); break;
    case 0x90c4b: camera_turned_behind(m); break;
    case 0x9031e: camera_saved_view(m); break;
    case 0x906a2: camera_top_view(m); break;
    case 0x90537: camera_look_at_point(m); break;
    case 0x907ae: camera_fly_in(m); break;
    case 0x8fe75: camera_saved_view_request(m); break;
    case 0x8ff60: camera_beside_mode(m, 0x1000, false); break;
    case 0x8ffdb: camera_beside_mode(m, 0x3000, true); break;
    case 0x90059: camera_beside_mode(m, 0, false); break;
    case 0x900d1: camera_beside_mode(m, 0x2000, false); break;
    case 0x90a80: camera_circle(m, false); break;
    case 0x90b67: camera_circle(m, true); break;
    case 0x90e5f: case 0x910df: case 0x9112a: camera_hold(m); break;
    case 0x8fe04: camera_front(m); break;
    default: fallback.call(mode - m.shift, {}); break;
  }
  if (locked) {
    if (ship_at_camera(m) != 0) {
      m.w32(req + 0x10, 0);
      m.w32(req + 0xc, 0);
      request_camera(m, m.r32(m.r32(m.g(kShips)) + 0xc), 0);
    }
    pick_camera_request(m);
  }
}

}  // namespace afu::space
