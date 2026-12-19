// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/warp.h"

#include <cmath>

#include "afu/space/ai.h"
#include "afu/space/math3d.h"
#include "afu/space/stars.h"

namespace afu::space {
namespace {

std::int32_t ri(Mem& m, std::uint32_t a) { return std::int32_t(m.r32(a)); }
std::uint32_t clock(Mem& m) { return m.r32(m.g(0x159554)); }

// a record the platform allocates (0x279a8) with a sprite actor of `file` (0x23ce6), at `depth`
// (0x124b8), on the window list (0x20d30)
std::uint32_t sprite_window(Mem& m, Fallback& fb, std::uint32_t line, std::uint32_t file, std::int32_t depth) {
  std::uint32_t w = fb.call(0x279a8, {0xb8, m.g(0xfc4fd), line});
  if (w != 0) w = fb.call(0x23ce6, {w, m.g(file), 0});
  fb.call(0x124b8, {w, std::uint32_t(depth)});
  fb.call(0x20d30, {w});
  return w;
}

void free_window(Fallback& fb, std::uint32_t w) {
  if (w != 0) fb.call(0x279d0, {fb.call(0x240f2, {w, 0})});
}

}  // namespace

void warp_out(Mem& m, Fallback& fb, std::uint32_t ship, std::uint32_t esp) {
  const std::uint32_t ebp = esp - 0x10;
  bool cannot = false, all_far = true;
  const bool player = (ri(m, ship + 0x15) >> 24) == 2;
  const std::uint32_t record = m.r32(ship + 0x564);
  if (m.r32(ship + 0x24) != 0) cannot = true;
  if (m.r8(ship + 0x2a) & 0x10) cannot = true;
  std::int32_t a, b;
  if (player) {
    a = system_health(m, record, 32, 3, 0xf81ab);  // 0x6fc4f: the reactors
    if (a < 0x19) cannot = true;
    b = system_health(m, record, 27, 5, 0xf81bb);  // 0x6fdcb: the drives
    if (b < 0x19) cannot = true;
  } else {
    a = system_health(m, record, 17, 3, 0xf818b);  // 0x6f99f
    if (a < 0x19) cannot = true;
    b = system_health(m, record, 15, 2, 0xf819b);  // 0x6facf
    if (b < 0x19) cannot = true;
  }
  const std::uint32_t sys = m.r32(record + 0x20);
  const std::int32_t port = ri(m, sys + 0x10a4), starboard = ri(m, sys + 0x1140);
  if (port < 0xc8 || starboard < 0xc8) cannot = true;
  const std::int32_t reach = port * 0x1e + starboard * 0x1e + b * 0x64 + a * 0x12c;
  if (cannot) {
    if (m.r32(m.g(0x20fb74)) == 0) {
      if (player) {
        fb.call(0x7515c, {0x81, 0x123, 0});
        fb.call(0x7515c, {0x82, 0x246, 1});
        fb.call(0x92bc8, {m.r32(ship + 0x1c), m.g(0xfc48c)});    // "Warp engage failed."
        if (a < 0x32) fb.call(0x92bc8, {m.r32(ship + 0x1c), m.g(0xfc4a0)});  // "Combined reactor output inadequate."
        if (b < 0x32) fb.call(0x92bc8, {m.r32(ship + 0x1c), m.g(0xfc4c4)});  // "Combined drive output inadequate."
      }
    } else {
      m.w32(m.g(0x20fb74), 0);
      m.w32(m.g(0x20fb78), 0);
    }
    return;
  }
  fb.note(player ? "warp out: the player's ship (the bridge viewer, then away)" : "warp out: a computer ship");
  fb.call(0x75090, {0x71, 0});
  fb.call(0x23940, {2, 2});
  fb.call(0x14964, {0});
  // a warp film (0x15 + a random one of the 0x159ebc shown so far)
  const std::uint32_t name = ebp - 0x74;
  const std::uint32_t pick = random_below(m, std::uint32_t((ri(m, m.g(0x159eb9)) >> 24) - 1));  // 0x281dd
  fb.call(0x19dc1, {pick + 0x15, name});
  fb.call(0x1a1c6, {name});
  fb.call(0x14964, {0});
  const std::uint32_t pal = fb.call(0x2160c, {m.g(0xfc4e6), fb.call(0x16894, {})});  // STANDARD.PAL
  for (std::uint32_t k = 0; k < 0x180; ++k) m.w8(m.g(0x20f868) + k, m.r8(pal + k));
  fb.call(0x21655, {pal});
  fb.call(0x148f8, {});
  // the viewer as the ship goes to warp: cheap.pic and three sprites for 0x369
  fb.call(0x1499c, {m.g(0xfc4f3), 0x21});
  fb.call(0x345ba, {0, 0, 0x27f, 0x1df});
  const std::uint32_t scan = sprite_window(m, fb, 0x75c, 0xfc511, -0x7d0);   // viewscan.spr
  const std::uint32_t screen = sprite_window(m, fb, 0x760, 0xfc532, -0x5dc); // viewscr.spr
  const std::uint32_t warped = sprite_window(m, fb, 0x764, 0xfc552, -0x5dc); // vwwarped.spr
  const std::uint32_t until = clock(m) + 0x369;
  do {
    fb.call(0x1be4d, {m.g(0x18aa44), 0});
    fb.call(0x2769f, {});
  } while (ri(m, m.g(0x159554)) < std::int32_t(until));
  free_window(fb, warped);
  free_window(fb, screen);
  free_window(fb, scan);
  const std::uint32_t list = m.r32(m.g(0x211380));
  if (m.r32(list + 0x38) != 0) m.w32(m.r32(m.g(0x2115b8)) + 0xc, m.r32(list + 0x38));
  // the ship far away along its heading: (reach + reach / 4)
  float out[3];
  const std::int32_t d = (reach >> 2) + reach;
  vector_along(out, float(d), ri(m, ship + 0x150), ri(m, ship + 0x154));  // 0xb8190
  m.wf(ship + 0x12c, float(m.rf(ship + 0x12c) + out[0]));
  m.wf(ship + 0x130, float(m.rf(ship + 0x130) + out[1]));
  m.wf(ship + 0x134, float(m.rf(ship + 0x134) + out[2]));
  for (const std::uint32_t at : {0x13b0u, 0x14e8u, 0x144cu, 0x10a4u, 0x1140u}) m.w32(sys + at, 0);
  fb.call(0x14964, {0});
  fb.call(0x1499c, {m.g(0xfc55f), 0x61});  // spc00a.pic
  fb.call(0x345ba, {0, 0, 0x27f, 0x1df});
  m.w32(m.g(0x167f8c), 0xffffffff);
  m.w8(m.g(0x210e04), 1);
  const std::uint32_t L = m.r32(m.g(0x211380));
  if (m.r32(L) > 1)
    for (std::uint32_t i = 1; i < m.r32(L); ++i) {
      float p[3], q[3];
      for (int k = 0; k < 3; ++k) {
        p[k] = m.rf(m.r32(L + 0x10 + 4 * i) + 0x12c + 4 * std::uint32_t(k));
        q[k] = m.rf(m.r32(L + 0x10) + 0x12c + 4 * std::uint32_t(k));
      }
      const float dist = distance(p, q);  // 0xb81ec
      if (!(dist >= m.rf(m.g(0xfc56a)))) all_far = false;
    }
  if (all_far) {
    m.w8(m.g(0x210d54), 0);
    fb.call(0x7865d, {});
  }
}

void set_autowarp_place(Mem& m, std::int32_t code) {
  for (std::uint32_t k = 0; k < 0x17; ++k) {
    const std::uint32_t r = m.g(0x159f38) + k * 0x10;
    if (ri(m, r) != code) continue;
    for (std::uint32_t j = 0; j < 5; ++j) m.w16(m.g(0x210344) + 2 * j, m.r16(r + 4 + 2 * j));
    return;
  }
}

void autowarp_out(Mem& m, Fallback& fb, std::uint32_t ship, std::uint32_t esp) {
  (void)esp;
  bool cannot = m.r32(m.g(0x210dc0)) != 0;  // at red alert
  const std::uint32_t record = m.r32(ship + 0x564);
  if ((ri(m, ship + 0x15) >> 24) != 2) cannot = true;
  if (m.r32(ship + 0x24) != 0) cannot = true;
  if (m.r8(ship + 0x2a) & 0x10) cannot = true;
  if (system_health(m, record, 17, 3, 0xf818b) < 0x4b) cannot = true;  // 0x6f99f
  if (system_health(m, record, 15, 2, 0xf819b) < 0x32) cannot = true;  // 0x6facf
  const std::uint32_t sys = m.r32(record + 0x20);
  if (ri(m, sys + 0x10a4) < 0x2ee || ri(m, sys + 0x1140) < 0x2ee) cannot = true;
  if (cannot) {
    fb.call(0x92bc8, {m.r32(ship + 0x1c), m.g(0xfc56e)});  // "Warp engage failed."
    fb.call(0x7515c, {0x81, 0x123, 0});
    fb.call(0x7515c, {0x82, 0x246, 1});
    return;
  }
  // to the nearer of two places (0x4f7ec): where the ship is (the astro record 0x210764 +0x14..)
  const std::uint32_t at = m.r32(m.g(0x210764));
  auto sq = [&](std::uint32_t o, std::int32_t c) {
    const std::int32_t v = ri(m, at + o) - c;
    return v * v;
  };
  const float d1 = float(std::sqrt(double(sq(0x14, 0x26) + sq(0x18, 0x3f) + sq(0x1c, 0x19))));  // 0xb6d50
  const float d2 = float(std::sqrt(double(sq(0x14, 3) + sq(0x18, 0x5a) + sq(0x1c, 0x6e))));
  set_autowarp_place(m, d1 > d2 ? 1 : 0);
  const std::uint32_t list = m.r32(m.g(0x211380));
  if (m.r32(list + 0x38) != 0) m.w32(m.r32(m.g(0x2115b8)) + 0xc, m.r32(list + 0x38));
  fb.call(0x14964, {0});
  const std::uint32_t pal = fb.call(0x2160c, {m.g(0xfc582), fb.call(0x16894, {})});  // STANDARD.PAL
  for (std::uint32_t k = 0; k < 0x180; ++k) m.w8(m.g(0x20f868) + k, m.r8(pal + k));
  fb.call(0x21655, {pal});
  fb.call(0x148f8, {});
  m.w32(m.g(0x210350), 1);
  m.w32(m.g(0x210354), 0x2da);
  if (m.r8(m.g(0x210df4)) & 4) fb.call(0x826ff, {});
  if (m.r8(m.g(0x210df4)) & 1) fb.call(0x6d1b4, {});
  m.w32(m.g(0x210ae8), 0x104);
  m.w32(m.g(0x210df8), 1);
  m.w32(m.g(0x210dc0), 0);
}

}  // namespace afu::space
