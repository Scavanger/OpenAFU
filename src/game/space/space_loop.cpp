// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/space_loop.h"
#include "afu/space/sound.h"
#include "afu/space/gfx.h"
#include "afu/space/small.h"

#include <cstring>

#include "afu/space/ai.h"
#include "afu/space/camera.h"
#include "afu/space/flight.h"
#include "afu/space/fx.h"
#include "afu/space/math3d.h"
#include "afu/space/panels.h"
#include "afu/space/raster.h"
#include "afu/space/scanner.h"
#include "afu/space/sensors.h"
#include "afu/space/stars.h"
#include "afu/space/weapons.h"

namespace afu::space {

void space_frame(Mem& m, Fallback& fallback, std::uint32_t ebp) {
  const std::uint32_t esp = ebp - 0x30;
  const std::uint32_t clk = m.g(0x159554), dt = m.g(0x210e10), last = m.g(0x210e0c);
  const std::uint32_t done = ebp - 0x4, ship_i = ebp - 0x8, running = ebp - 0xc;
  auto gi = [&](std::uint32_t a) { return std::int32_t(m.r32(m.g(a))); };
  m.w32(dt, m.r32(clk) - m.r32(last));
  m.w32(last, m.r32(clk));
  m.w32(ebp - 0x20, std::int32_t(m.r32(dt)) > 1 ? m.r32(dt) : 1);
  m.w32(dt, m.r32(ebp - 0x20));
  m.w32(ebp - 0x24, std::int32_t(m.r32(dt)) >= 0x123 ? 0x123 : m.r32(dt));
  m.w32(dt, m.r32(ebp - 0x24));
  m.wf(m.g(0x210e00), float(double(std::int32_t(m.r32(dt))) / double(m.rf(m.g(0xfb7a2)))));
  clear_rows(m, gi(0x16838c), gi(0x168390), gi(0x168394) - 1, gi(0x168398) - 1, 0);  // 0x14a94
  mark_dirty_rows(m, gi(0x16838c), gi(0x168390), gi(0x168394) - 1, gi(0x168398) - 1);  // 0x345ba
  update_stars(m);       // 0x85356
  begin_frame(m);        // 0xbcd34
  update_camera(m, fallback);  // 0x8f7cc
  const std::uint32_t ships = m.r32(m.g(0x211380));
  for (m.w32(ship_i, 0); m.r32(ship_i) < m.r32(ships); m.w32(ship_i, m.r32(ship_i) + 1))
    ship_frame(m, fallback, m.r32(ships + 0x10 + 4 * m.r32(ship_i)), esp - 8);  // 0x94c83
  const std::uint32_t player = m.r32(ships + 0xc);
  if (player == 0) {
    m.w32(running, 0);
  } else {
    m.w32(ebp - 0x28, (m.r8(player + 0x28) & 0x80) ? 1 : 0);
    if (m.r32(ebp - 0x28) != 0 || m.r32(player + 0x24) != 0) m.w32(running, 0);
  }
  if (m.r32(ships + 4) != 0) {
    float p[3], q[3];
    m.rfv(m.r32(ships + 4) + 0x12c, p, 3);
    m.rfv(m.r32(ships + 0xc) + 0x12c, q, 3);
    const float d = distance(p, q);  // 0xb81ec
    m.wf(ebp - 0x2c, d);
    m.wf(ebp - 0x10, d);
    if (d > m.rf(m.g(0xfb7a6))) enemy_escaped(m, fallback);  // 0x8512e
  }
  if (m.r32(m.g(0x210d88)) != 0) wreck_frame(m, fallback, esp - 4);  // 0x7bd96
  if (m.r32(m.g(0x210df8)) != 0) return;  // leaving: 0x82c57
  if (m.r32(m.g(0x210e90)) != 0) torpedoes(m, fallback, esp - 4);  // 0x868ee
  if (gi(0x210e08) >= 2) double_view(m);  // 0xbdc60
  if (m.r8(m.r32(m.g(0x1896a4)) + 0x74) != 0 && m.r32(running) != 0) sensor_display(m, fallback);  // 0x895f9
  weapon_readouts(m, fallback, gi(0x210e18));        // 0x86fac
  system_gauges(m, fallback, gi(0x210e18) != 0);     // 0x88919
  if (m.r32(running) != 0 && m.r8(m.g(0x210e04)) == 0) {
    const std::uint32_t view = m.r32(m.g(0x210e18));
    m.w32(ebp - 0x30, view);
    if (view == 2)
      target_display(m, fallback, 0, esp - 8);  // 0x91ebb
    else if (view == 3) {
      if (m.r32(m.g(0x210d8c)) != 0) self_destruct_countdown(m, fallback, esp - 4);  // 0x7c834
    } else if (view == 5)
      target_display(m, fallback, 1, esp - 8);
    scanner_status(m, fallback, esp - 4 - 0x58);  // 0x9268d
  }
  fallback.call(0x2769f, {});
  if (m.r8(m.g(0x20f6e8)) != 0) {
    m.w8(m.g(0x20f6e8), 0);
    m.w8(m.g(0x20f6e9), 0);
    m.w8(m.g(0x20f6ea), 0);
    m.w8(m.g(0x20f8ec), 7);
    m.w8(m.g(0x20f8ed), 0x1d);
    m.w8(m.g(0x20f8ee), 0x2e);
    fallback.call(0x33bda, {m.g(0x20f6e8), 1, 0});
    fallback.call(0x33bda, {m.g(0x20f6e8), 1, 0xac});
  }
  if (m.r8(done) == 0 && m.r32(running) != 0) m.w8(done, space_input(m, fallback, m.r32(ebp - 0x14), esp - 8));  // 0x82e27
  fallback.call(0x30846, {m.r32(dt)});
  const std::uint32_t sd = m.r32(m.g(0x210d8c));
  if (sd != 0 && !(std::int32_t(sd) >= std::int32_t(m.r32(clk))) && m.r32(running) != 0)
    destroy_ship(m, fallback, m.r32(m.r32(m.g(0x211380)) + 0xc), esp - 8 - 0x10);  // 0x7b1c7
  sound_service(m, fallback);
}

void clear_panel_area(Mem& m) {
  clear_rows(m, 0x7d, 0x12e, 0x1dd, 0x1da, 0);  // 0x14a94
  mark_dirty_rows(m, 0x7d, 0x12e, 0x1dd, 0x1da);  // 0x345ba
}

void space_start(Mem& m, Fallback& fallback, std::uint32_t esp) {
  const std::uint32_t ebp = esp - 0x10;
  m.w32(ebp - 0x14, 0);
  m.w8(ebp - 0x4, 0);
  m.w32(ebp - 0xc, 1);
  m.w32(ebp - 0x8, 0);
  const std::int32_t view = std::int32_t(m.r32(m.g(0x210e18)));
  if (view <= -1 || view >= 6) m.w32(m.g(0x210e18), 3);
  m.w32(m.g(0x210df8), 0);
  m.w32(m.g(0x167eec), 1);
  const std::uint32_t v = effects_volume(m);
  play_sound(m, fallback, m.g(0xfb790), std::int32_t(0), 8, std::uint8_t(1), v);  // "ENTERPRI.RAC"
  fallback.call(0x27a54, {m.r32(m.g(0x1896a0)) + 4});
  fallback.call(0x27af4, {m.r32(m.g(0x1896a0)) + 4});
}

void space_panel(Mem& m, Fallback& fallback, std::uint32_t ebp) {
  const std::uint32_t screens = m.g(0x1896a4), view = m.g(0x210e18);
  m.w32(ebp - 0x14, m.r32(screens) + 0x14 + m.r32(view) * 0x10);
  unlight_buttons(m, m.r32(m.r32(screens) + 0x7c), 6);  // 0x2891e
  m.w8(m.r32(m.r32(screens) + 0x7c) + m.r32(view) * 0x40, 1);
  clear_panel_area(m);  // 0x833f1
  if (m.r32(view) == 1) {
    m.w32(ebp - 0x1c, m.r32(m.r32(m.r32(screens) + 0x28) + 0x9f8));
    const std::int32_t spread = std::int32_t(m.r32(m.g(0x210e94)));
    fallback.call(0xb0b03, {m.r32(m.r32(ebp - 0x1c) + 0x10), m.g(0xfb79d), std::uint32_t(spread / 0x2e)});
  }
  draw_items(m, fallback, m.r32(ebp - 0x14));
  m.w8(ebp - 0x4, 0);
  m.w8(m.g(0x210e04), 0);
  m.w32(m.g(0x210e10), 0);
  m.w32(m.g(0x210e0c), m.r32(m.g(0x159554)));
  m.w32(m.g(0x167744), 7);
}

bool space_leave(Mem& m, Fallback& fallback, std::uint32_t ebp) {
  const std::uint32_t esp = ebp - 0x30;
  target_display(m, fallback, 0x10, esp - 8);  // 0x91ebb
  if (m.r32(m.r32(m.g(0x211380))) <= 1) {
    m.w8(m.g(0x210d54), 0);
    alert_off(m, fallback);  // 0x7865d
  }
  if (m.r32(m.g(0x210df8)) == 0) return false;
  fallback.call(0x22ce4, {0});
  m.w32(ebp - 0x18, m.r32(m.g(0x210ae8)));
  return true;
}

std::uint32_t space_loop(Mem& m, Fallback& fallback, std::uint32_t esp) {
  const std::uint32_t ebp = esp - 0x10;
  space_start(m, fallback, esp);
  for (;;) {
    space_panel(m, fallback, ebp);
    for (;;) {
      space_frame(m, fallback, ebp);
      if (m.r32(m.g(0x210df8)) != 0) break;
      if (m.r8(ebp - 0x4) != 0 || m.r8(m.g(0x210e04)) != 0) break;
    }
    if (space_leave(m, fallback, ebp)) return m.r32(ebp - 0x18);
  }
}

std::uint32_t space_battle(Mem& m, Fallback& fallback, std::uint32_t esp) {
  const std::uint32_t ebp = esp - 0x10;
  space_start(m, fallback, esp);  // 0x827c4..0x82859
  for (;;) {
    space_panel(m, fallback, ebp);  // 0x82859..0x82915
    for (;;) {
      space_frame(m, fallback, ebp);  // 0x82915..0x82c52
      if (m.r8(ebp - 4) != 0 || m.r8(m.g(0x210e04)) != 0 || m.r32(m.g(0x210df8)) != 0) break;
    }
    if (space_leave(m, fallback, ebp)) break;  // 0x82c57..
  }
  return m.r32(ebp - 0x18);
}

}  // namespace afu::space
