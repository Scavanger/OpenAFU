// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/setup.h"
#include "afu/space/panels.h"
#include "afu/space/space_loop.h"
#include "afu/space/weapons.h"
#include <algorithm>
#include <cstring>

#include "afu/space/ai.h"
#include "afu/space/camera.h"
#include "afu/space/decode.h"
#include "afu/space/camera3d.h"
#include "afu/space/fx.h"
#include "afu/space/gfx.h"
#include "afu/space/levels.h"
#include "afu/space/lists.h"
#include "afu/space/scanner.h"
#include "afu/space/viewport.h"
#include "afu/space/widgets.h"
#include "afu/space/math3d.h"
#include "afu/space/models.h"
#include "afu/space/release.h"
#include "afu/space/sound.h"
#include "afu/space/tactics.h"
#include "afu/space/stars.h"

namespace afu::space {
namespace {

void free_block(Mem& m, Fallback& fb, std::uint32_t p, std::uint32_t file, std::uint32_t line) {
  fb.call(0x27714, {p, m.g(file), line});  // Free
}
// The original's out-of-memory report: MonoPrint(a1, a2), MonoPrint(b1, b2, line), FatalError(0, message,
// errno 0x12e60).
void fatal(Mem& m, Fallback& fb, std::uint32_t a1, std::uint32_t a2, std::uint32_t b1, std::uint32_t b2,
           std::uint32_t line, std::uint32_t message) {
  fb.call(0x27eac, {m.g(a1), m.g(a2)});
  fb.call(0x27eac, {m.g(b1), m.g(b2), line});
  const std::uint32_t r = fb.call(0x12e60, {});
  fb.call(0x1422c, {0, m.g(message), r});
}
std::uint32_t gl(Mem& m, std::uint32_t a) { return m.r32(m.g(a)); }

}  // namespace

void stop_table_category(Mem& m, Fallback& fb, std::uint32_t n) {
  if (m.r8(m.g(0x189558)) == 0) return;
  stop_category(m, fb, m.r32(m.g(0x164c4c) + n * 0x14));  // 0x75217
}

void power_readout_init(Mem& m, std::uint32_t ship, std::uint32_t out) {
  if (ship == 0) ship = gl(m, 0x1896a8);
  const std::uint32_t sys = m.r32(ship + 0x20);
  for (std::int32_t i = 0; i < std::int32_t(m.r32(ship + 0x24)); ++i) {
    m.w32(sys + std::uint32_t(i) * 0x9c + 0x4c, 0);
    m.w32(sys + std::uint32_t(i) * 0x9c + 0x48, 0);
  }
  const bool player = ship == gl(m, 0x1896a8);
  const std::uint32_t a = player ? 0x21 : 0x11, b = player ? 0x22 : 0x12, c = player ? 0x20 : 0x13;
  auto clock = [&] { return m.r32(m.g(0x159554)); };
  m.w32(out, 0xffff);
  m.w32(out + 4, 0x14);
  m.w32(out + 8, 0x123);
  m.w32(out + 0xc, clock());
  m.w32(out + 0x10, clock());
  m.w32(out + 0x14, 0x64);
  m.w32(out + 0x18, sys + a * 0x9c);
  m.w32(out + 0x1c, 0xffff);
  m.w32(out + 0x20, 0x4b);
  m.w32(out + 0x24, 0x123);
  m.w32(out + 0x28, clock());
  m.w32(out + 0x2c, clock());
  m.w32(out + 0x30, 0x64);
  m.w32(out + 0x34, sys + b * 0x9c);
  m.w32(out + 0x38, 0x960);
  m.w32(out + 0x3c, 0x123);
  m.w32(out + 0x40, clock());
  m.w32(out + 0x48, 0x113);
  m.w32(out + 0x4c, 0);
  m.w32(out + 0x50, 2);
  m.w32(out + 0x60, 0);
  m.w32(out + 0x64, 0);
  m.w32(out + 0x44, sys + c * 0x9c);
}

void set_fade(Mem& m, std::uint32_t obj, std::uint32_t v) {
  std::uint32_t mat = m.r32(m.r32(m.r32(m.r32(obj + 0xc4) + 0x18) + 8) + 0xc);
  for (std::int32_t i = 0; i < std::int32_t(m.r32(obj + 0x118)); ++i) {
    if (mat != 0) m.w32(mat + 4, v);
    mat += 0x24;
  }
  m.w32(obj + 0x110, v);
}

void free_presets(Mem& m, Fallback& fb) {
  for (std::uint32_t i = 0; i < 5; ++i) {
    const std::uint32_t a = m.g(0x210d64) + 4 * i;
    if (m.r32(a) != 0) fb.call(0x21655, {m.r32(a)});
    m.w32(a, 0);
  }
}

void free_camera_records(Mem& m, Fallback& fb) {
  if (gl(m, 0x211340) == 0) return;
  free_block(m, fb, gl(m, 0x211340), 0xfc679, 0x14e);
  m.w32(m.g(0x211340), 0);
  if (gl(m, 0x211344) == 0) return;
  free_block(m, fb, gl(m, 0x211344), 0xfc68d, 0x154);
  m.w32(m.g(0x211344), 0);
}

void clear_target_displays(Mem& m) {
  for (std::uint32_t a : {0x211374u, 0x211378u}) {
    if (gl(m, a) == 0) continue;
    m.w32(gl(m, a) + 0x38, 0);
    m.w32(gl(m, a) + 0x30, 0);
    m.w32(gl(m, a) + 0x34, 0);
  }
  m.w32(m.g(0x211374), 0);
  m.w32(m.g(0x211378), 0);
}

void free_message_log(Mem& m, Fallback& fb) {
  free_block(m, fb, gl(m, 0x211370), 0xfc79e, 0x3e5);
  m.w32(m.g(0x211370), 0);
}

void free_ship_list(Mem& m, Fallback& fb) {
  if (gl(m, 0x211380) == 0 || gl(m, 0x211384) == 0) return;
  list_free_all(m, fb, gl(m, 0x211384), m.g(0x27714));
  m.w32(m.g(0x211384), 0);
  free_block(m, fb, gl(m, 0x211380), 0xfcf72, 0x50b);
  m.w32(m.g(0x211380), 0);
  m.w8(m.g(0x211400), 0);
}

void ship_slots(Mem& m, std::uint32_t ship, std::uint32_t list) {
  for (std::uint32_t i = 0; i < 0x10; ++i) m.w32(ship + 0xd0 + 4 * i, 0);
  std::uint32_t k = 0;
  for (std::uint32_t n = list; n != 0; n = m.r32(n + 8))
    if (m.r32(n) != 0) m.w32(ship + 0xd0 + 4 * k++, m.r32(n));
}

void print_ships(Mem& m, Fallback& fb) {
  if (gl(m, 0x211380) == 0) return;
  fb.call(0x27eac, {m.g(0xfd0d7)});
  fb.call(0x27eac, {m.g(0xfd0ef)});
  fb.call(0x27eac, {m.g(0xfd106), m.r32(gl(m, 0x211380))});
  fb.call(0x27eac, {m.g(0xfd119)});
  for (std::uint32_t i = 0; i < m.r32(gl(m, 0x211380)); ++i) {
    const std::uint32_t s = m.r32(gl(m, 0x211380) + 0x10 + 4 * i);
    const std::int32_t kind = std::int32_t(m.r32(s + 0x15)) >> 24;
    fb.call(0x27eac, {m.g(0xfd130), i + 1, std::uint32_t(kind), m.r32(m.g(0x167ff0) + std::uint32_t(kind) * 4)});
  }
}

std::uint32_t lookup_1680b8(Mem& m, std::uint32_t record) {
  for (std::uint32_t i = 0;; ++i) {
    const std::uint32_t key = m.r32(m.g(0x1680b8) + 8 * i);
    if (key == m.r32(record)) return m.r32(m.g(0x1680bc) + 8 * i);
    if (key == 0xffffffffu) return 0;
  }
}

void reset_menu(Mem& m, Fallback& fb) {
  for (std::uint32_t i = 0; i < 7; ++i) {
    const std::uint32_t b = m.r32(m.r32(gl(m, 0x1896a4) + 0x58) + (i + 0x1e) * 0x54 + 0x20);
    m.w32(b + 4, 0);
    m.w32(b + 0x44, 0xffffffff);
    m.w8(b + 1, 0);
    m.w32(b + 0x40, 0);
    m.w32(b + 0x4c, 0);
    m.w32(b + 0x48, 0xffffffff);
  }
  if (gl(m, 0x2113cc) == 0 || gl(m, 0x2113d0) == 0) return;
  for (std::uint32_t n = gl(m, 0x2113cc); n != 0; n = m.r32(n + 8)) {
    const std::uint32_t g = m.r32(n);
    m.w32(g, 0);
    m.w32(g + 4, 0);
    list_free_all(m, fb, m.r32(g + 0xc), m.g(0x27714));
    m.w32(g + 0xc, 0);
  }
  list_free_all(m, fb, gl(m, 0x2113cc), m.g(0x27714));
  m.w32(m.g(0x2113cc), 0);
  m.w32(m.g(0x2113d0), 0);
  m.w32(m.g(0x1680f0), 0xffffffff);
  m.w32(m.g(0x2113d4), 0);
  m.w32(m.g(0x2113c8), 0);
}

void default_keys(Mem& m) {
  for (std::uint32_t i = 0; i < 0x10; ++i) m.w32(m.g(0x211404) + 4 * i, m.r32(m.g(0x1680f4) + 4 * i));
}

void to_render_frame(Mem& m, std::uint32_t p, std::uint32_t out) {
  m.w32(out, m.r32(p));
  m.w32(out + 4, m.r32(p + 8));
  m.w32(out + 8, m.r32(p + 4) ^ 0x80000000u);  // fchs
}

void set_render_flags(Mem& m, std::uint32_t v) { m.w32(m.g(0x236980), v); }
void add_render_flags(Mem& m, std::uint32_t v) { m.w32(m.g(0x236980), m.r32(m.g(0x236980)) | v); }
void set_ambient(Mem& m, std::uint32_t v) { m.w32(m.g(0x237088), v); }
void default_ambient(Mem& m) {
  m.w32(m.g(0x23707c), 0);
  m.w32(m.g(0x237088), 0x3ecccccd);
}
void clear_caches(Mem& m) {
  for (std::uint32_t a : {0x23699cu, 0x236998u, 0x2369a8u, 0x2369a0u, 0x2369f4u}) m.w32(m.g(a), 0);
  m.w32(m.g(0x1888a8), 0);  // 0xc8670
}

void free_stars(Mem& m, Fallback& fb) { fb.call(0x279d0, {gl(m, 0x210e4c)}); }
void free_scanner_buffer(Mem& m, Fallback& fb) {
  fb.call(0x279d0, {gl(m, 0x210e98)});
  m.w32(m.g(0x210e98), 0);
}

void free_screen_pictures(Mem& m, Fallback& fb) {
  const std::uint32_t screen = gl(m, 0x1896a4);
  if (m.r32(screen + 0xc) != 0) {
    free_block(m, fb, m.r32(screen + 0xc), 0xfb8f9, 0x556);
    m.w32(gl(m, 0x1896a4) + 0xc, 0);
  }
  if (gl(m, 0x210dfc) == 0) return;
  const std::uint32_t r = gl(m, 0x210dfc);
  if (r != 0) fb.call(0x279d0, {fb.call(0x21b24, {r, 0})});
  m.w32(m.g(0x210dfc), 0);
}

void scatter_stars(Mem& m) {
  std::uint32_t p = gl(m, 0x210e4c);
  for (std::uint32_t i = 0; i < 0x5dc; ++i, p += 0xc) {
    m.w32(p, random_below(m, 0xc));  // 0x281dd
    const double x = double(std::int32_t(random_below(m, 0x770)));
    m.wf(p + 4, float(x - double(m.rf(m.g(0x167748)))));
    const double y = double(std::int32_t(random_below(m, 0x770)));
    m.wf(p + 8, float(y - double(m.rf(m.g(0x16774c)))));
  }
}

void make_stars(Mem& m, Fallback& fb) {
  m.w32(m.g(0x210e4c), fb.call(0x279e0, {0x4650, m.g(0xfb940), 0x8c}));
  fb.call(0xb1b79, {0x4bc});  // srand
  if (gl(m, 0x210e4c) == 0) fatal(m, fb, 0xfb976, 0xfb953, 0xfb98d, 0xfb97a, 0x91, 0xfb9b1);
  scatter_stars(m);  // 0x852bb
}

void make_scanner_buffer(Mem& m, Fallback& fb) {
  m.w32(m.g(0x210e98), fb.call(0x279e0, {0x2260, m.g(0xfb9f0), 0x166}));
  if (gl(m, 0x210e98) == 0) fatal(m, fb, 0xfba1f, 0xfba05, 0xfba38, 0xfba23, 0x169, 0xfba5c);
  for (std::uint32_t k = 0; k < 0x2260; k += 4) m.w32(gl(m, 0x210e98) + k, 0);  // memset 0xb1560
}

void free_engineering_screen(Mem& m, Fallback& fb) {
  for (std::uint32_t i = 0; i < 5; ++i) {
    const std::uint32_t a = gl(m, 0x1896a0) + i * 16 + 0x38;
    if (m.r32(a) != 0) free_block(m, fb, m.r32(a), 0xf7a61, 0x57f);
    m.w32(gl(m, 0x1896a0) + i * 16 + 0x38, 0);
  }
  free_block(m, fb, m.r32(gl(m, 0x1896a0) + 0x84), 0xf7a76, 0x584);
  if (gl(m, 0x210af0) != 0) {
    const std::uint32_t r = gl(m, 0x210af0);
    if (r != 0) fb.call(0x279d0, {fb.call(0x21b24, {r, 0})});
    m.w32(m.g(0x210af0), 0);
  }
  for (std::uint32_t k = 0; k < 0x14; ++k) m.w8(gl(m, 0x1896a0) + 0x88 + k, 0);  // memset 0xb1560
}

void free_debris(Mem& m, Fallback& fb) {
  for (std::uint32_t n = gl(m, 0x210d88); n != 0; n = m.r32(n + 8)) {
    const std::uint32_t e = m.r32(n);
    for (std::uint32_t i = 0; i < 6; ++i) {
      free_entity(m, fb, m.r32(e + 0x2e8 + 4 * i), false);  // 0x95500
      m.w32(e + 0x2e8 + 4 * i, 0);
      const std::uint32_t r = m.r32(e + i * 0x7c + 0x18);
      m.w32(m.r32(r + 8) + 0xc, 0);
      release_model(m, fb, m.r32(r + 8));  // 0xba96c
      free_block(m, fb, m.r32(e + i * 0x7c + 0x18), 0xf9ad7, 0x411);
    }
    free_block(m, fb, e, 0xf9ae7, 0x414);
  }
  list_free_all(m, fb, gl(m, 0x210d88), 0);
  m.w32(m.g(0x210d88), 0);
}

void free_explosions(Mem& m, Fallback& fb) {
  free_debris(m, fb);  // 0x7c45d
  for (std::uint32_t i = 0; i < 4; ++i) {
    const std::uint32_t a = m.g(0x210d78) + 4 * i;
    if (m.r32(a) != 0) free_anim(m, fb, m.r32(a));  // 0x789b4
    m.w32(a, 0);
  }
}

void free_all_tactics(Mem& m, Fallback& fb) {
  for (std::uint32_t i = 0; i < m.r32(gl(m, 0x211380)); ++i) {
    const std::uint32_t s = m.r32(gl(m, 0x211380) + 0x10 + 4 * i);
    if (s == 0) continue;
    if (m.r32(s + 0x550) != 0) free_tactics(m, fb, m.r32(s + 0x550));  // 0x7cf24
    m.w32(m.r32(gl(m, 0x211380) + 0x10 + 4 * i) + 0x550, 0);
  }
  reset_menu(m, fb);  // 0x977aa
  if (gl(m, 0x210dac) != 0) list_free_all(m, fb, gl(m, 0x210dac), 0);
  if (gl(m, 0x210d98) != 0) list_free_all(m, fb, gl(m, 0x210d98), 0);
  m.w32(m.g(0x210d98), 0);
  m.w32(m.g(0x210dac), 0);
}

void default_submeshes(Mem& m, std::uint32_t obj) {
  auto model = [&] { return m.r32(m.r32(m.r32(obj + 0xc4) + 0x18) + 8); };
  for (std::int32_t k = 0xc; k <= 0x4a; ++k) hide_submesh(m, model(), k);  // 0xbb498
  for (std::int32_t k = 0; k < 9; ++k) show_submesh(m, model(), k + 0xc);  // 0xbb4cc
}

void attach_tactics(Mem& m, Fallback& fb, std::uint32_t ship, std::uint32_t name) {
  if (ship == 0) {
    fb.call(0x27eac, {m.g(0xf9c4e)});
    return;
  }
  m.w32(ship + 0x550, load_tactics_file(m, fb, name));  // 0x7d0c1
  if (m.r32(ship + 0x550) == 0) {
    fb.call(0x27eac, {m.g(0xf9c78), name});
    return;
  }
  m.w32(m.r32(ship + 0x550) + 0x20, m.r32(ship + 0x1c));
  m.w32(m.r32(ship + 0x550) + 0x24, ship);
  m.w8(ship + 0x554, 1);
}

void system_gauge(Mem& m, std::uint32_t out, std::uint32_t k, std::uint32_t scale) {
  const std::uint32_t s = m.r32(gl(m, 0x1896a8) + 0x20) + k * 0x9c;
  const double v = double(std::int32_t(m.r32(s + 0x30))) / double(std::int32_t(m.r32(s + 0x38)));
  m.w32(out, std::uint32_t(truncate_to_int(v * m.rd(m.g(scale)))));
  m.w32(out + 4, m.r32(out));
  m.w32(out + 0x2c, s);
}

void sensor_record(Mem& m, std::uint32_t ship, std::uint32_t a, std::uint32_t b) {
  m.w32(ship + 0x7b0, 0);
  m.w8(ship + 0x711, 0);
  m.w32(ship + 0x714, a);
  m.w32(ship + 0x718, b);
  for (std::uint32_t o = 0x71c; o <= 0x728; o += 4) m.w32(ship + o, 0);
  for (std::uint32_t k = 0; k < 0x3c; k += 4) {  // memset 0xb1560
    m.w32(ship + 0x72c + k, 0);
    m.w32(ship + 0x768 + k, 0);
  }
}

void sensors_init(Mem& m) {
  for (std::uint32_t i = 0; i < m.r32(gl(m, 0x211380)); ++i) {
    const std::uint32_t s = m.r32(gl(m, 0x211380) + 0x10 + 4 * i);
    const std::uint32_t v = m.r32(m.g(0x167b08) + std::uint32_t(std::int32_t(m.r32(s + 0x15)) >> 24) * 4);
    sensor_record(m, s, v, v);  // 0x8955b
  }
  for (std::uint32_t k = 0; k < 0x1a4; k += 4) m.w32(m.g(0x2110d0) + k, 0);  // memset
  const std::uint32_t p = m.r32(gl(m, 0x211380) + 0xc) + 0x12c;
  for (std::uint32_t k = 0; k < 0xc; k += 4) m.w32(m.g(0x2110b8) + k, m.r32(p + k));  // memcpy
}

void make_camera_records(Mem& m, Fallback& fb) {
  if (gl(m, 0x211340) != 0) free_camera_records(m, fb);  // 0x8f36d
  m.w32(m.g(0x211340), fb.call(0x276ec, {0x4b0, m.g(0xfc5a4), m.g(0xfc590), 0x134}));
  if (gl(m, 0x211340) == 0) fatal(m, fb, 0xfc5bb, 0xfc5ac, 0xfc5d3, 0xfc5bf, 0x135, 0xfc5f7);
  m.w32(m.g(0x211344), fb.call(0x276ec, {0x2c, m.g(0xfc61a), m.g(0xfc606), 0x137}));
  if (gl(m, 0x211344) == 0) fatal(m, fb, 0xfc62f, 0xfc621, 0xfc647, 0xfc633, 0x138, 0xfc66b);
  m.w32(gl(m, 0x211344) + 0x28, 0);
  for (std::uint32_t k = 0; k < 0x2c; k += 4) m.w32(gl(m, 0x211344) + k, 0);  // memset
  if (gl(m, 0x211340) != 0) m.w32(gl(m, 0x211340), 0);  // 0x8f5ed: memset(table, 0, 4)
}

void camera_out_of_ships(Mem& m, std::uint32_t esp) {
  const std::uint32_t s = ship_at_camera(m);  // 0x8fa44
  if (s == 0) return;
  const std::uint32_t cam = gl(m, 0x211344), local = esp - 0x10 - 0x10;
  float out[3];
  vector_along(out, m.rf(s + 0x2c), std::int32_t(m.r32(cam + 4)), std::int32_t(m.r32(cam + 8)));  // 0xb8190
  for (int k = 0; k < 3; ++k) {
    m.wf(local + 4 * std::uint32_t(k), out[k]);
    m.wf(cam + 0x1c + 4 * std::uint32_t(k), float(double(m.rf(cam + 0x1c + 4 * std::uint32_t(k))) + double(out[k])));
  }
  set_camera_position(m, local);  // 0xb96b0
}

void place_camera(Mem& m, std::uint32_t esp) {
  const std::uint32_t list = gl(m, 0x211380);
  const std::uint32_t t = m.r32(list + 4) != 0 ? m.r32(list + 4) : m.r32(list + 0xc);
  const std::uint32_t local = esp - 0x10 - 0x14;
  to_render_frame(m, m.r32(t + 0xc4), local);  // 0xbb638
  const float d = float(double(m.rf(m.g(0x167ee4))) * double(m.rf(t + 0x2c)));
  const std::uint32_t cam = gl(m, 0x211344);
  m.w32(cam + 0x1c, m.r32(local));
  m.wf(cam + 0x20, float(double(m.rf(local + 4)) - double(d)));
  m.w32(cam + 0x24, m.r32(local + 8));
  camera_out_of_ships(m, esp - 0x10 - 0x14 - 4);  // 0x8faf8
  set_camera_position(m, gl(m, 0x211344) + 0x1c);  // 0xb96b0
  set_camera_angles(m, m.r32(gl(m, 0x211344) + 4), m.r32(gl(m, 0x211344) + 8), m.r32(gl(m, 0x211344) + 0xc), true);  // 0xb96f8
}

namespace {

// 0x78830(anim, esp): its COMP chunks (frames: width, height, data); the first loop test reads the
// original's uninitialised chunk size (esp - 0x28).
bool read_anim_frames(Mem& m, Fallback& fb, std::uint32_t a, std::uint32_t esp) {
  std::int32_t count = 0;
  if (m.r32(m.r32(a + 0x7c)) != 0x53505254) {  // "TRPS"
    fb.call(0x27eac, {m.g(0xf916d), m.g(0xf9155), m.g(0xf9143), 0x6f});
    return false;
  }
  std::uint32_t p = m.r32(a + 0x7c) + 0xc;
  std::uint32_t size = m.stale32(esp - 0x28);  // never set before the loop: what 0x2160c left there
  while (p < m.r32(a + 0x80) && size != 0) {
    std::uint32_t q = p;
    const std::uint32_t id = m.r32(q);
    q += 4;
    size = m.r32(q);
    q += 4;
    if (id == 0x434f4d50) {  // "COMP"
      m.w32(a + 0x14, m.r32(q));
      m.w32(a + 0x18, m.r32(q + 4));
      q += 8;
      m.w32(a + 0x1c + 4 * std::uint32_t(count), q);
      p += size;
      ++count;
    } else if (id == 0x4c495354) {  // "LIST"
      p += 0x10;
    } else {
      p += size;
    }
  }
  if (count >= 0x18) fatal(m, fb, 0xf91a3, 0xf918a, 0xf91b9, 0xf91a7, 0x92, 0xf91dd);
  m.w32(a + 0xc, std::uint32_t(count));
  return true;
}

}  // namespace

std::uint32_t load_anim(Mem& m, Fallback& fb, std::uint32_t name, std::uint32_t esp) {
  const std::uint32_t a = fb.call(0x276ec, {0x88, m.g(0xf900e), m.g(0xf8ffc), 0x31});
  if (a == 0) fatal(m, fb, 0xf9024, 0xf9015, 0xf903a, 0xf9028, 0x34, 0xf905e);
  const std::uint32_t size_at = esp - 0x10 - 4;
  m.w32(a + 0x7c, fb.call(0x2160c, {name, size_at}));
  if (m.r32(a + 0x7c) == 0) fatal(m, fb, 0xf9089, 0xf906d, 0xf909f, 0xf908d, 0x3a, 0xf90c3);
  m.w32(a + 0x80, m.r32(a + 0x7c) + m.r32(size_at));
  m.w32(a + 0x10, 0);
  m.w32(a + 8, 0);
  m.w32(a + 4, 0x1e);
  if (!read_anim_frames(m, fb, a, esp - 0x10 - 0xc - 8)) fatal(m, fb, 0xf90f4, 0xf90df, 0xf910a, 0xf90f8, 0x49, 0xf912e);  // 0x78830
  m.w8(a + 0x84, 1);
  m.w32(a, 0x53505254);
  return a;
}

void unpack_anim(Mem& m, Fallback& fb, std::uint32_t a, std::uint32_t file) {
  if (m.r32(a + 0x7c) == 0) return;
  if (m.r32(a) != 0x53505254) {
    fb.call(0x27eac, {m.g(0xf9375), m.g(0xf935b), m.g(0xf9349), 0x121});
    return;
  }
  if (m.r8(a + 0x84) == 0) {
    fb.call(0x27eac, {m.g(0xf93c8), m.g(0xf93a4), m.g(0xf9392), 0x127});
    return;
  }
  const std::uint32_t count = m.r32(a + 0xc);
  const std::uint32_t frame = m.r32(a + 0x14) * m.r32(a + 0x18) + 0x10;
  const std::uint32_t size = frame * count + count * 4;
  const std::uint32_t block = file != 0 ? fb.call(0x276ec, {size, file, m.g(0xf93e5), 0x12e})
                                        : fb.call(0x276ec, {size, m.g(0xf9409), m.g(0xf93f7), 0x130});
  std::uint32_t p = block;
  for (std::int32_t i = 0; i < std::int32_t(count); ++i) {
    unpack_picture(m, m.r32(a + 0x14), m.r32(a + 0x18), m.r32(a + 0x1c + 4 * std::uint32_t(i)), p);  // 0x333ad
    m.w32(a + 0x1c + 4 * std::uint32_t(i), p + 4);
    p += m.r32(a + 0x14) * m.r32(a + 0x18) + 0x10;
  }
  free_block(m, fb, m.r32(a + 0x7c), 0xf9410, 0x13b);
  m.w32(a + 0x7c, block);
  m.w32(a + 0x80, block + size);
  m.w8(a + 0x84, 0);
}

void load_shield_anim(Mem& m, Fallback& fb, std::uint32_t ship, std::uint32_t name, std::uint32_t esp) {
  const std::uint32_t a = load_anim(m, fb, name, esp - 0x10 - 8);  // 0x786bc
  m.w32(m.r32(ship + 0x70c) + 0x2c, a);
  m.w32(m.r32(m.r32(ship + 0x70c) + 0x2c) + 4, 0);
  if (m.r32(m.r32(ship + 0x70c) + 0x2c) == 0) return;
  unpack_anim(m, fb, m.r32(m.r32(ship + 0x70c) + 0x2c), m.g(0xfc97e));  // 0x78c4a
  m.w32(m.r32(m.r32(ship + 0x70c) + 0x2c) + 4, 0x48);
}

void place_ship(Mem& m, std::uint32_t ship, std::uint32_t pos) {
  m.w32(ship + 0x12c, m.r32(pos));
  m.w32(ship + 0x130, m.r32(pos + 8));
  m.w32(ship + 0x134, m.r32(pos + 4));
  place_object(m, m.r32(ship + 0xc4), pos);  // 0xbb658
  place_object(m, m.r32(m.r32(ship + 0x704) + 0xb0), pos);
}

void turn_ship(Mem& m, std::uint32_t ship, std::uint32_t a, std::uint32_t b, std::uint32_t c) {
  m.w32(ship + 0x150, a);
  m.w32(ship + 0x154, b);
  m.w32(ship + 0x158, c);
  turn_object(m, m.r32(ship + 0xc4), a, b, c);  // 0xbb69c
}

void place_blips(Mem& m) {
  if (gl(m, 0x211380) == 0) return;
  for (std::uint32_t i = 0; i < m.r32(gl(m, 0x211380)); ++i) {
    const std::uint32_t s = m.r32(gl(m, 0x211380) + 0x10 + 4 * i);
    if (s == 0) continue;
    float f[3];
    f[0] = m.rf(m.r32(s + 0xc4));
    f[1] = m.rf(m.r32(s + 0xc4) + 8);
    f[2] = -m.rf(m.r32(s + 0xc4) + 4);  // 0xbb638 into a local
    const std::uint32_t b = m.r32(s + 0xcc);
    if (b == 0) continue;
    if (m.r32(s + 0x24) != 0) m.w8(b + 4, m.r8(b + 4) & 0xdf);
    else m.w8(b + 4, m.r8(b + 4) | 0x20);
    const double d = double(m.rf(m.g(0xfd0d3)));
    m.w32(b + 0x10, std::uint32_t(truncate_to_int(double(f[0]) / d)));
    m.w32(b + 0x14, std::uint32_t(truncate_to_int(double(f[1]) / d)));
    m.w32(b + 0x18, std::uint32_t(truncate_to_int(double(f[2]) / d)));
    m.w32(b + 0x104, 1);
  }
}

void scale_model(Mem& m, std::uint32_t model, float scale) {
  const std::uint32_t mesh = m.r32(m.r32(model + 0x18) + 8);
  for (std::int32_t i = 0; i < std::int32_t(m.r32(mesh + 4)); ++i) {
    const std::uint32_t g = m.r32(mesh + 8) + std::uint32_t(i) * 0x2c;
    for (std::int32_t j = 0; j < std::int32_t(m.r32(g)); ++j) {
      const std::uint32_t v = m.r32(g + 0xc) + std::uint32_t(j) * 0xc;
      for (std::uint32_t k = 0; k < 3; ++k) m.wf(v + 4 * k, float(double(m.rf(v + 4 * k)) * double(scale)));
    }
  }
}

void load_explosions(Mem& m, Fallback& fb, std::uint32_t esp) {
  for (std::uint32_t i = 0; i < 4; ++i) {
    const std::uint32_t slot = m.g(0x210d78) + 4 * i;
    m.w32(slot, load_anim(m, fb, m.r32(m.g(0x165874) + 4 * i), esp - 0x10 - 4 - 8));  // 0x786bc
    if (m.r32(slot) == 0) fb.call(0x27eac, {m.g(0xf9656), m.g(0xf962f), m.g(0xf961f), 0x10c});
    unpack_anim(m, fb, m.r32(slot), m.g(0xf9673));  // 0x78c4a
  }
}

void make_phaser_emitter(Mem& m, Fallback& fb, std::uint32_t ship, std::uint32_t name, std::uint32_t esp) {
  m.w32(ship + 0x558, fb.call(0x276ec, {0x7c, m.g(0xfba8b), m.g(0xfba76), 0x191}));
  const std::uint32_t model = load_model(m, fb, esp - 0x10 - 8 - 8, m.g(0xfba92));  // 0xba4a4
  if (model == 0) fatal(m, fb, 0xfbab7, 0xfba9d, 0xfbad0, 0xfbabb, 0x194, 0xfbaf4);
  const std::uint32_t r = fb.call(0x276ec, {0x68, m.g(0xfbb23), m.g(0xfbb0e), 0x196});
  m.w32(r, 0x3e800);
  m.w32(r + 4, 0x300);
  m.w32(r + 8, model);
  m.w32(r + 0x34, 0);
  m.w32(r + 0x38, 0);
  m.w32(r + 0x3c, model);
  m.w32(m.r32(ship + 0x558) + 0x18, r);
  load_materials(m, fb, esp - 0x10 - 8 - 0xc, m.r32(m.r32(m.r32(ship + 0x558) + 0x18) + 8), m.g(0xfbb2b));  // 0xbaacc
  m.w32(ship + 0x55c, load_anim(m, fb, name, esp - 0x10 - 8 - 8));  // 0x786bc
  unpack_anim(m, fb, m.r32(ship + 0x55c), m.g(0xfbb36));  // 0x78c4a
  if (m.r32(ship + 0x55c) == 0) fatal(m, fb, 0xfbb5d, 0xfbb3e, 0xfbb76, 0xfbb61, 0x1a7, 0xfbb9a);
  m.w32(ship + 0x560, new_anim_texture(m, fb, m.r32(ship + 0x55c), m.g(0xfbbb9)));  // 0x890c0
  if (m.r32(ship + 0x560) == 0) fatal(m, fb, 0xfbbe2, 0xfbbc3, 0xfbbfb, 0xfbbe6, 0x1ac, 0xfbc1f);
  attach_anim_texture(m, m.r32(ship + 0x558), m.r32(ship + 0x560), m.g(0xfbc3e));  // 0x8927c
}

void full_sliders(Mem& m) {
  for (std::uint32_t k = 0x1f; k <= 0x24; ++k) m.w32(m.r32(m.r32(gl(m, 0x1896a4) + 0x18) + k * 0x54 + 0x20) + 4, 0x64);
  m.w8(m.g(0x210e04), 1);
}

void raise_shields(Mem& m, Fallback& fb, bool on) {
  const std::uint32_t eng = m.r32(m.r32(gl(m, 0x211380) + 0xc) + 0x564);
  const std::uint32_t box = m.r32(m.r32(gl(m, 0x1896a4) + 0x48) + 0xa4c);
  auto shown = [&] { return gl(m, 0x210e18) == 3 && gl(m, 0x167744) == 7; };
  if (!on) {
    m.w8(box + 1, 0);
    if (shown()) draw_button_picture(m, box);  // 0x315c7
    sound_by_id(m, fb, 0x61, 0);  // 0x75090
    return;
  }
  m.w8(box + 1, 1);
  if (shown()) draw_button_picture(m, box);
  log_message(m, fb, 2, m.g(0xf94bc));  // 0x92bc8
  const std::uint32_t player = m.r32(gl(m, 0x211380) + 0xc);
  const bool full = (m.r8(player + 0x2b) & 4) == 0 && m.r8(gl(m, 0x1896a0) + 0xac) != 0;
  m.w8(player + 0x2b, m.r8(player + 0x2b) | 4);
  for (std::int32_t i = 0; i < std::int32_t(m.r32(eng + 0x24)); ++i) {
    const std::uint32_t s = m.r32(eng + 0x20) + std::uint32_t(i) * 0x9c;
    if (m.r32(s + 0x20) != 7 || m.r32(s + 0x60) != 0) continue;
    m.w32(s + 0x34, m.r32(s + 0x38));
    m.w32(s + 0x98, m.r32(s + 0x38));
    m.w32(s + 0x90, m.r32(s + 0x38));
    if (full) m.w32(s + 0x30, m.r32(s + 0x38));
    if (m.r32(s + 0x88) != 0) m.w32(m.r32(s + 0x88), 0x64);
  }
  sound_after(m, fb, 0x60, 0);  // 0x75383
}

void choose_power_level(Mem& m, Fallback& fb, std::int32_t level, std::uint32_t esp) {
  if (level < 0 || level > 4) return;
  if (gl(m, 0x1896a8) == 0) return;
  auto shown = [&] { return gl(m, 0x210e18) == 3 && gl(m, 0x167744) == 7; };
  if (std::uint32_t(level) != gl(m, 0x210d5c)) {
    const std::uint32_t slot = m.g(0x210d64) + std::uint32_t(level) * 4;
    std::uint32_t table = m.r32(slot);
    if (table == 0) {
      const std::uint32_t ebp = esp - 0x10, digits = ebp - 4, name = ebp - 0x1c;
      // itoa 0xb70af, strcpy 0xb14f9 ("level"), strcat 0xb151e (digits, ".dat")
      m.w8(digits, std::uint8_t('0' + level));
      m.w8(digits + 1, 0);
      std::uint32_t p = name;
      for (std::uint32_t q = m.g(0xf9534); m.r8(q) != 0; ++q) m.w8(p++, m.r8(q));
      for (std::uint32_t q = digits; m.r8(q) != 0; ++q) m.w8(p++, m.r8(q));
      for (std::uint32_t q = m.g(0xf953a); m.r8(q) != 0; ++q) m.w8(p++, m.r8(q));
      m.w8(p, 0);
      const std::uint32_t where = fb.call(0x16894, {});
      m.w32(slot, fb.call(0x2160c, {name, where}));
      if (m.r32(slot) == 0) return;
      table = m.r32(slot);
    }
    for (std::int32_t i = 0; i < std::int32_t(m.r32(gl(m, 0x1896a8) + 0x24)); ++i) {
      const std::uint32_t s = m.r32(gl(m, 0x1896a8) + 0x20) + std::uint32_t(i) * 0x9c;
      m.w32(s + 0x98, m.r32(table + std::uint32_t(i) * 4));
      m.w32(s + 0x90, m.r32(table + std::uint32_t(i) * 4));
    }
    if (level == 4) battle_stations(m, fb);  // 0x7a560
    sound_by_id(m, fb, level, 0);  // 0x75090
    if (level < 4) {
      m.w8(m.g(0x210d61), 0);
      if (m.r32(gl(m, 0x1896a4)) == 0) {
        const std::uint32_t box = m.r32(m.r32(gl(m, 0x1896a4) + 0x48) + 0xa4c);
        m.w8(box + 1, 0);
        if (shown()) draw_button_picture(m, box);  // 0x315c7
      }
    }
  }
  if (m.r32(gl(m, 0x1896a4)) == 0) {
    for (std::uint32_t k = 0; k < 5; ++k) m.w8(m.r32(m.r32(gl(m, 0x1896a4) + 0x48) + (k + 0x23) * 0x54 + 0x20), 0);
    const std::uint32_t box = m.r32(m.r32(gl(m, 0x1896a4) + 0x48) + (std::uint32_t(level) + 0x23) * 0x54 + 0x20);
    m.w8(box, 1);
    if (shown()) draw_cleared_box(m, box);  // 0x32073
  }
  m.w32(m.g(0x210d5c), std::uint32_t(level));
}

std::uint8_t make_phaser_banks(Mem& m, Fallback& fb, std::uint32_t ship, std::uint32_t name, std::uint32_t esp) {
  static const std::uint32_t kTables[10][4] = {
      {0x167858, 2, 0x16787c, 2}, {0x1677ec, 2, 0x167810, 2}, {0x167780, 2, 0x1677a4, 6}, {0x167930, 2, 0x167954, 2},
      {0x16799c, 2, 0x1679c0, 2}, {0x1678c4, 2, 0x1678e8, 2}, {0x167780, 2, 0x1677a4, 2}, {0x167a50, 2, 0x167a08, 2},
      {0x167abc, 2, 0x167a74, 2}, {0x167930, 2, 0x167954, 2}};
  const std::uint8_t type = m.r8(ship + 0x18);
  if (type > 9) {
    fb.call(0x27eac, {m.g(0xfbd56)});
    return 0;
  }
  const auto& t = kTables[type];
  for (std::uint32_t i = 0; i < t[1]; ++i)  // memcpy 0xb2829
    for (std::uint32_t k = 0; k < 0xc; k += 4) m.w32(ship + 0x56c + i * 0xc + k, m.r32(m.g(t[0]) + i * 0xc + k));
  for (std::uint32_t i = 0; i < t[3]; ++i)
    for (std::uint32_t k = 0; k < 0xc; k += 4) m.w32(ship + 0x59c + i * 0x3c + 0x10 + k, m.r32(m.g(t[2]) + i * 0xc + k));
  m.w32(ship + 0x590, t[3]);
  const bool player = (std::int32_t(m.r32(ship + 0x15)) >> 24) == 2;
  const std::uint32_t base = m.r32(m.r32(ship + 0x564) + 0x20) + (player ? 0x7ec : 0x4e0);
  for (std::uint32_t i = 0; i < m.r32(ship + 0x590); ++i) {
    const std::uint32_t slot = ship + 0x59c + i * 0x3c;
    m.w32(slot, fb.call(0x276ec, {0x7c, m.g(0xfbd7e), m.g(0xfbd69), 0x7b0}));
    if (m.r32(slot) == 0) fatal(m, fb, 0xfbd8f, 0xfbd85, 0xfbda8, 0xfbd93, 0x7b1, 0xfbdcc);
    const std::uint32_t model = load_model(m, fb, esp - 0x10 - 0x2c - 8, m.g(0xfbdd6));  // 0xba4a4
    if (model == 0) fatal(m, fb, 0xfbdfa, 0xfbde1, 0xfbe13, 0xfbdfe, 0x7b4, 0xfbe37);
    const std::uint32_t r = fb.call(0x276ec, {0x68, m.g(0xfbe65), m.g(0xfbe50), 0x7b6});
    m.w32(r, 0x3e800);
    m.w32(r + 4, 0x300);
    m.w32(r + 8, model);
    m.w32(r + 0x34, 0);
    m.w32(r + 0x38, 0);
    m.w32(r + 0x3c, model);
    m.w32(m.r32(slot) + 0x18, r);
    load_materials(m, fb, esp - 0x10 - 0x2c - 0xc, m.r32(m.r32(m.r32(slot) + 0x18) + 8), m.g(0xfbe6d));  // 0xbaacc
    m.w32(slot + 4, player ? m.r32(gl(m, 0x1896a4) + 0x88) + i * 0x30 : 0);
    m.w32(slot + 0xc, base + i * 0x9c);
    m.w32(slot + 8, 0);
  }
  m.w32(ship + 0x598, load_anim(m, fb, name, esp - 0x10 - 0x2c - 8));  // 0x786bc
  if (m.r32(ship + 0x598) == 0) fatal(m, fb, 0xfbe98, 0xfbe78, 0xfbeb1, 0xfbe9c, 0x7d0, 0xfbed5);
  unpack_anim(m, fb, m.r32(ship + 0x598), m.g(0xfbef5));  // 0x78c4a
  return 1;
}

void load_screen_pictures(Mem& m, Fallback& fb) {
  if (gl(m, 0x210dfc) != 0) {
    const std::uint32_t r = gl(m, 0x210dfc);
    if (r != 0) fb.call(0x279d0, {fb.call(0x21b24, {r, 0})});
    m.w32(m.g(0x210dfc), 0);
  }
  const std::uint32_t p = fb.call(0x279a8, {0x10, m.g(0xfb862), 0x542});
  m.w32(m.g(0x210dfc), p != 0 ? fb.call(0x21aa9, {p, m.g(0xfb877)}) : p);
  const std::uint32_t n = std::uint32_t(std::int32_t(std::int16_t(fb.call(0x42d80, {gl(m, 0x210dfc)}))));
  m.w32(gl(m, 0x1896a4) + 0xc, fb.call(0x276ec, {n * 4, m.g(0xfb896), m.g(0xfb881), 0x546}));
  if (m.r32(gl(m, 0x1896a4) + 0xc) == 0) fatal(m, fb, 0xfb8ad, 0xfb89e, 0xfb8c6, 0xfb8b1, 0x549, 0xfb8ea);
  for (std::uint32_t i = 0; i < n; ++i) {
    const std::uint32_t pic = fb.call(0x21b52, {gl(m, 0x210dfc), std::uint32_t(std::int32_t(std::int16_t(i)))});
    m.w32(m.r32(gl(m, 0x1896a4) + 0xc) + 4 * i, pic);
  }
}

void show_space_screen(Mem& m, Fallback& fb, std::uint32_t esp) {
  const std::uint32_t rect = esp - 0x10 - 0x10;
  m.w32(rect, 0);
  m.w32(rect + 4, 0);
  m.w32(rect + 8, 0x27f);
  m.w32(rect + 0xc, 0x1df);
  fb.call(0x35064, {rect});
  fb.call(0x279a4, {});
  fb.call(0x1499c, {m.g(0xfb90e), 1});
  m.w8(gl(m, 0x1896a4) + 0x74, 1);
  const std::uint32_t v[7] = {0x13f, 0x17, 0x27f, 0xf3, 0x140, 0xdc, 0x3abf};
  for (std::uint32_t k = 0; k < 7; ++k) m.w32(m.g(0x16838c) + 4 * k, v[k]);
  screen_view(m, fb);  // 0x9a6cf
  mark_dirty_rows(m, 0, 0, 0x27f, 0x1df);  // 0x345ba
  fb.call(0x2769f, {});
  fb.call(0x28149, {});
  fb.call(0xb1b79, {m.r32(m.g(0x159554)) & 0xff});  // srand
}

namespace {

std::uint32_t str_len(Mem& m, std::uint32_t p) {  // 0xb14e0
  std::uint32_t n = 0;
  while (m.r8(p + n) != 0) ++n;
  return n;
}
std::int32_t str_icmp(Mem& m, std::uint32_t a, std::uint32_t b) {  // 0xb2dfb / 0xb2e10
  for (;; ++a, ++b) {
    std::uint8_t x = m.r8(a), y = m.r8(b);
    if (x >= 'A' && x <= 'Z') x = std::uint8_t(x + 0x20);
    if (y >= 'A' && y <= 'Z') y = std::uint8_t(y + 0x20);
    if (x != y || y == 0) return std::int32_t(x) - std::int32_t(y);
  }
}
std::uint32_t str_str(Mem& m, std::uint32_t s, std::uint32_t t) {  // 0xbfbd0
  const std::uint32_t n = str_len(m, t), len = str_len(m, s);
  if (n == 0) return s;
  for (std::uint32_t i = 0; i + n <= len; ++i) {
    bool ok = true;
    for (std::uint32_t k = 0; k < n && ok; ++k) ok = m.r8(s + i + k) == m.r8(t + k);
    if (ok) return s + i;
  }
  return 0;
}

}  // namespace

std::int32_t ship_kind_of(Mem& m, std::uint32_t name, std::uint32_t flags) {
  if (str_len(m, name) > 10) m.w8(name + 10, 0);
  struct K { std::uint32_t text; int how; std::uint32_t bits; std::int32_t kind; };
  // how: 0 or into byte 1, 1 or into the dword, 2 set the dword
  static const K kKinds[] = {{0xfd146, 0, 0xfe, 0},        {0xfd14d, 0, 0xfe, 1},        {0xfd155, 0, 0xde, 2},
                             {0xfd160, 1, 0x0800fe00, 3},  {0xfd168, 1, 0x08007e00, 9},  {0xfd16f, 0, 0x86, 4},
                             {0xfd175, 1, 0x0800de00, 5},  {0xfd17d, 1, 0x08008000, 6},  {0xfd186, 0, 0xfe, 7},
                             {0xfd18f, 1, 0x08008000, 8},  {0xfd197, 2, 0x10000, -2},    {0xfd19c, 2, 0x20000, -2},
                             {0xfd1a1, 2, 0x40000, -2}};
  for (const K& k : kKinds) {
    if (str_icmp(m, name, m.g(k.text)) != 0) continue;
    if (k.how == 0) m.w8(flags + 1, std::uint8_t(m.r8(flags + 1) | k.bits));
    else if (k.how == 1) m.w32(flags, m.r32(flags) | k.bits);
    else m.w32(flags, k.bits);
    return k.kind;
  }
  return -1;
}

void ship_descriptions(Mem& m, Fallback& fb, std::uint32_t esp) {
  const std::uint32_t buf = esp - 0x10 - 0x110;
  for (std::uint32_t i = 0; i < m.r32(gl(m, 0x211380)); ++i) {
    const std::uint32_t s = m.r32(gl(m, 0x211380) + 0x10 + 4 * i);
    if (m.r32(s + 0x14) == 0) continue;
    for (std::uint32_t k = 0;; ++k) {  // strcpy 0xb14f9
      const std::uint8_t c = m.r8(m.r32(s + 0x14) + k);
      m.w8(buf + k, c);
      if (c == 0) break;
    }
    std::uint32_t p = buf;
    for (std::uint32_t q = str_str(m, p, m.g(0xfc7bc)); q != 0; q = str_str(m, p, m.g(0xfc7bc))) {
      m.w8(q++, 0);
      m.w8(q++, 0);
      if (m.r8(p) != 0) log_message(m, fb, m.r32(s + 0x1c), p);  // 0x92bc8
      while (m.r8(q) == ' ') m.w8(q++, 0);
      p = q;
    }
    if (m.r8(p) != 0) log_message(m, fb, m.r32(s + 0x1c), p);
  }
}

std::uint32_t load_picture_texture(Mem& m, Fallback& fb, std::uint32_t name, std::uint32_t esp) {
  const std::uint32_t ebp = esp - 0x10, info = ebp - 0x2c, ext = ebp - 8;
  if (fb.call(0x9a7ed, {name, m.g(0xfbfac)}) == 0) return 0;
  std::uint32_t at = str_len(m, name) - 3;
  for (std::uint32_t j = 0; j < 3; ++j, ++at) {
    std::uint32_t c = std::uint32_t(std::int32_t(std::int8_t(m.r8(name + at))));
    if (std::int32_t(c) >= 'a' && std::int32_t(c) <= 'z') c -= 0x20;  // toupper 0xb2de9
    m.w8(ext + j, std::uint8_t(c));
  }
  m.w32(info + 0xc, 0);
  m.w32(info + 0x10, 0);
  auto same3 = [&](std::uint32_t t) {  // strnicmp 0xb1809
    for (std::uint32_t k = 0; k < 3; ++k) {
      std::uint8_t x = m.r8(ext + k), y = m.r8(m.g(t) + k);
      if (x >= 'A' && x <= 'Z') x = std::uint8_t(x + 0x20);
      if (y >= 'A' && y <= 'Z') y = std::uint8_t(y + 0x20);
      if (x != y) return false;
      if (x == 0) return true;
    }
    return true;
  };
  const std::uint32_t callee = esp - 0x10 - 0x2c - 8;
  std::int16_t r = std::int16_t(m.r32(ebp - 4));  // its -4: unset for another extension
  if (same3(0xfbfaf)) r = std::int16_t(decode_gif(m, fb, info, callee));  // 0xbeb94
  else if (same3(0xfbfb3)) r = std::int16_t(decode_lbm(m, fb, info, callee));  // 0xbf428
  else if (same3(0xfbfb7)) r = std::int16_t(decode_pcx(m, fb, info));  // 0xbfa1c
  std::uint32_t t = 0;
  if (r == 0) {
    t = fb.call(0x276ec, {0x1c, name, m.g(0xfbfbb), 0x94});
    if (t == 0) {
      free_block(m, fb, m.r32(info + 0xc), 0xfbfd0, 0x98);
      return 0;
    }
    free_block(m, fb, m.r32(info + 0xc), 0xfbfe5, 0x9c);
    m.w32(t, 0);
    m.w32(t + 0xc, std::uint32_t(std::int32_t(std::int16_t(m.r16(info)))));
    m.w32(t + 0x10, std::uint32_t(std::int32_t(std::int16_t(m.r16(info + 2)))));
    m.w32(t + 0x14, m.r32(info + 0x10));
    m.w32(t + 0x18, 0);
  }
  fb.call(0x9a8fb, {});
  return t;
}

std::uint32_t load_texture_set(Mem& m, Fallback& fb, std::uint32_t name, std::uint32_t esp) {
  const std::uint32_t ebp = esp - 0x10, count_at = ebp - 4, size_at = ebp - 8, tmp = ebp - 0xc;
  const std::uint32_t f = fb.call(0x9a7ed, {name, m.g(0xf967b)});
  m.w32(tmp, f);
  if (f == 0) {
    fb.call(0x27eac, {m.g(0xf96ae), m.g(0xf968e), m.g(0xf967e), 0x13d});
    return 0;
  }
  m.w32(count_at, 0);
  const std::uint32_t rec = fb.call(0x276ec, {0x10, m.g(0xf96db), m.g(0xf96cb), 0x141});
  fb.call(0x9a9ce, {size_at, 4});
  const std::uint32_t data = fb.call(0x276ec, {m.r32(size_at), m.g(0xf96f2), m.g(0xf96e2), 0x145});
  if (data == 0) fatal(m, fb, 0xf971c, 0xf96f6, 0xf9730, 0xf9720, 0x146, 0xf9754);
  fb.call(0x9a9ce, {count_at, 4});
  fb.call(0x9a9ce, {tmp, 2});
  fb.call(0x9aae3, {0x1e, 0});
  fb.call(0x9a9ce, {data, m.r32(size_at)});
  fb.call(0x9a8fb, {});
  const std::uint32_t count = m.r32(count_at);
  m.w32(rec, count);
  m.w32(rec + 4, fb.call(0x276ec, {count * 4, m.g(0xf978a), m.g(0xf977a), 0x157}));
  m.w32(rec + 8, fb.call(0x276ec, {count * 4, m.g(0xf97a2), m.g(0xf9792), 0x158}));
  m.w32(rec + 0xc, fb.call(0x276ec, {count * 4, m.g(0xf97b9), m.g(0xf97a9), 0x159}));
  for (std::int32_t i = 0; i < std::int32_t(m.r32(count_at)); ++i) {
    m.w32(tmp, std::uint32_t(i));
    const std::uint32_t e = data + std::uint32_t(i) * 0x24, k = std::uint32_t(i) * 4;
    if (m.r8(e + 0x10) != 0) {
      m.w32(m.r32(rec + 4) + k, load_picture_texture(m, fb, e + 0x10, esp - 0x10 - 0x1c - 8));  // 0x88da0
      m.w32(m.r32(rec + 8) + k, 0);
      m.w32(m.r32(rec + 0xc) + k, 0);
      fb.call(0x27eac, {m.g(0xf97c0), m.r32(m.r32(m.r32(rec + 4) + k))});
    } else {
      m.w32(m.r32(rec + 4) + k, 0);
      m.w32(m.r32(rec + 8) + k, 0);
      m.w32(m.r32(rec + 0xc) + k, 0);
    }
  }
  free_block(m, fb, data, 0xf97d4, 0x16d);
  fb.call(0x279a4, {});
  return rec;
}

std::int32_t str_cmp(Mem& m, std::uint32_t a, std::uint32_t b) {
  if (a == b) return 0;
  for (;; ++a, ++b) {
    const std::uint8_t x = m.r8(a), y = m.r8(b);
    if (x != y) return x < y ? -1 : 1;
    if (x == 0) return 0;
  }
}

std::uint32_t find_model(Mem& m, std::uint32_t name) {
  for (std::uint32_t e = m.r32(m.g(0x23699c)); e != 0; e = m.r32(e + 0x5c))
    if (str_cmp(m, e, name) == 0) return e;  // 0x9ab62
  return 0;
}

std::uint32_t start_3d(Mem& m, Fallback& fb) {
  if (m.r32(m.g(0x16cb84)) == 0) {
    const std::uint32_t p = fb.call(0x9a789, {0x10000});
    m.w32(m.g(0x16cb80), p);
    if (p == 0) {
      fb.call(0x9a7bf, {m.r32(m.g(0x16cb7c))});
      m.w32(m.g(0x16cb7c), 0);
      m.w32(m.g(0x16cb78), 0);
      return 1;
    }
  }
  if (depth_buffer(m, fb) != 0) {  // 0xbcc68
    fb.call(0x9a7bf, {m.r32(m.g(0x16cb80))});
    m.w32(m.g(0x16cb80), 0);
    return 1;
  }
  default_ambient(m);
  clear_caches(m);
  set_render_flags(m, 0);
  return 0;
}

namespace {
std::uint32_t cube_index(Mem& m, std::uint32_t r, std::uint32_t g, std::uint32_t b) {
  return std::uint32_t(m.r16(m.g(0x23c584) + 2 * r)) + m.r16(m.g(0x245d84) + 2 * g) + m.r16(m.g(0x245b84) + 2 * b);
}
std::uint8_t cube_colour(Mem& m, std::uint32_t r, std::uint32_t g, std::uint32_t b) {
  return m.r8(m.g(0x23db84) + cube_index(m, r, g, b));
}
std::uint32_t red(Mem& m, std::uint32_t c) { return m.r8(m.g(0x24e284) + c); }
std::uint32_t green(Mem& m, std::uint32_t c) { return m.r8(m.g(0x23c484) + c); }
std::uint32_t blue(Mem& m, std::uint32_t c) { return m.r8(m.g(0x23d884) + c); }
}  // namespace

void build_shade_table(Mem& m) {
  if (m.r32(m.g(0x2114bc)) != 0) return;
  const std::int32_t mr = std::int32_t(m.r32(m.g(0x237098))), mg = std::int32_t(m.r32(m.g(0x237094))),
                     mb = std::int32_t(m.r32(m.g(0x237090)));
  for (std::uint32_t c = 0; c < 0x100; ++c) {
    std::int32_t r = std::int32_t(red(m, c) << 17), g = std::int32_t(green(m, c) << 17), b = std::int32_t(blue(m, c) << 17);
    const std::int32_t dr = r >> 5, dg = g >> 5, db = b >> 5;
    std::uint32_t out = m.g(0x250384) + c;
    for (int k = 0; k < 0x21; ++k, out -= 0x100) {
      const std::int32_t x = std::min(r >> 16, mr), y = std::min(g >> 16, mg), z = std::min(b >> 16, mb);
      m.w8(out, cube_colour(m, std::uint32_t(x), std::uint32_t(y), std::uint32_t(z)));
      r -= dr;
      g -= dg;
      b -= db;
    }
  }
}

void set_light_colour(Mem& m, std::int32_t r, std::int32_t g, std::int32_t b) {
  m.w32(m.g(0x237098), std::uint32_t(r));
  m.w32(m.g(0x237094), std::uint32_t(g));
  m.w32(m.g(0x237090), std::uint32_t(b));
  m.w32(m.g(0x237084), std::uint32_t(g >> 3));
  m.w32(m.g(0x23708c), std::uint32_t(r >> 3));
  m.w32(m.g(0x237080), std::uint32_t(b >> 3));
  build_shade_table(m);
}

namespace {
std::uint32_t add_light(Mem& m, std::uint32_t kind, std::uint32_t x, std::uint32_t y, float z) {
  const std::uint32_t n = m.r32(m.g(0x23707c));
  if (n == 10) return 0;
  const std::uint32_t e = m.g(0x236f64) + n * 0x1c;
  m.w32(e, kind);
  m.w32(e + 4, x);
  m.wf(e + 8, -z);
  m.w32(e + 0xc, y);
  if (kind != 0) {
    float v[3];
    m.rfv(e + 4, v, 3);
    normalize(v, v);  // 0xb8250
    for (std::uint32_t k = 0; k < 3; ++k) m.wf(e + 4 + 4 * k, v[k]);
  }
  m.w32(m.g(0x23707c), n + 1);
  return 1;
}
}  // namespace
std::uint32_t add_direction_light(Mem& m, std::uint32_t x, std::uint32_t y, float z) { return add_light(m, 1, x, y, z); }
std::uint32_t add_point_light(Mem& m, std::uint32_t x, std::uint32_t y, float z) { return add_light(m, 0, x, y, z); }

void build_colour_cube(Mem& m) {
  std::uint32_t buf = m.r32(m.g(0x16cb80));
  if (buf == 0) buf = m.r32(m.g(0x2114ac));
  for (std::uint32_t i = 0; i < 0x4000; ++i) m.w32(buf + 4 * i, 0x7fff7fff);
  const std::uint32_t cube = m.g(0x23db84);
  for (std::uint32_t c = 0; c < 0x100; ++c) {
    const std::int32_t r = std::int32_t(red(m, c) >> 3), g = std::int32_t(green(m, c) >> 3), b = std::int32_t(blue(m, c) >> 3);
    m.w16(m.g(0x23d984) + 2 * c, m.r8(cube + std::uint32_t((r << 10) | (g << 5) | b)));
    std::uint32_t p = buf, cell = 0;
    std::int32_t plane = r * r + g * g + b * b, dr = 1 - 2 * r;
    for (int x = 0; x < 32; ++x) {
      std::int32_t row = plane, dg = 1 - 2 * g;
      plane += dr;
      dr += 2;
      for (int y = 0; y < 32; ++y) {
        std::int16_t d = std::int16_t(row);
        const std::int16_t db = std::int16_t(1 - 2 * b);
        for (int z = 0; z < 32; ++z) {
          if (d < std::int16_t(m.r16(p + 2 * std::uint32_t(z)))) {
            m.w8(cube + cell + std::uint32_t(z), std::uint8_t(c));
            m.w16(p + 2 * std::uint32_t(z), std::uint16_t(d));
          }
          d = std::int16_t(d + db + 2 * z);
        }
        p += 0x40;
        cell += 0x20;
        row += dg;
        dg += 2;
      }
    }
  }
}

void build_blend_table(Mem& m) {
  std::uint32_t out = m.g(0x250484);
  for (std::uint32_t a = 0; a < 0x100; ++a)
    for (std::uint32_t b = 0; b < 0x100; ++b)
      m.w8(out++, cube_colour(m, (red(m, a) + red(m, b)) >> 1, (green(m, a) + green(m, b)) >> 1, (blue(m, a) + blue(m, b)) >> 1));
}

void build_fade_table(Mem& m) {
  for (std::uint32_t c = 0; c < 0x100; ++c) {
    std::uint32_t r = 0, g = 0, b = 0, out = m.g(0x245f84) + 2 * c;
    for (int k = 0; k < 0x40; ++k, out += 0x200) {
      m.w16(out, std::uint16_t(cube_index(m, r >> 6, g >> 6, b >> 6)));
      r += red(m, c);
      g += green(m, c);
      b += blue(m, c);
    }
  }
}

void build_haze_table(Mem& m, std::int32_t r, std::int32_t g, std::int32_t b) {
  const std::uint32_t idx = cube_index(m, std::uint32_t(r), std::uint32_t(g), std::uint32_t(b));
  m.w32(m.g(0x26048c), std::uint32_t(r));
  m.w32(m.g(0x260494), std::uint32_t(g));
  m.w32(m.g(0x260484), std::uint32_t(b));
  m.w32(m.g(0x260490), idx);
  m.w32(m.g(0x260488), m.r8(m.g(0x23db84) + idx) * 0x01010101u);
  if (m.r32(m.g(0x2114bc)) != 0) return;
  for (std::uint32_t c = 0; c < 0x100; ++c) {
    std::int32_t x = std::int32_t(red(m, c) << 16), y = std::int32_t(green(m, c) << 16), z = std::int32_t(blue(m, c) << 16);
    const std::int32_t dx = ((r << 16) - x) >> 4, dy = ((g << 16) - y) >> 4, dz = ((b << 16) - z) >> 4;
    std::uint32_t out = m.g(0x23c784) + c;
    for (int k = 0; k < 0x11; ++k, out += 0x100) {
      m.w8(out, cube_colour(m, std::uint32_t(x >> 16), std::uint32_t(y >> 16), std::uint32_t(z >> 16)));
      x += dx;
      y += dy;
      z += dz;
    }
  }
}

void set_3d_palette(Mem& m, Fallback& fb, std::uint32_t pal) {
  fb.call(0xc04b8, {pal});
  if (m.r32(m.g(0x2114bc)) == 0) {
    build_colour_cube(m);
    build_blend_table(m);
    build_fade_table(m);
  }
  build_haze_table(m, 0xff, 0xff, 0xff);
  set_light_colour(m, 0xff, 0xff, 0xff);
  for (std::uint32_t c = 0; c < 0x100; ++c) {
    m.w8(m.g(0x24df84) + c, m.r8(pal + 3 * c));
    m.w8(m.g(0x24e084) + c, m.r8(pal + 3 * c + 1));
    m.w8(m.g(0x24e184) + c, m.r8(pal + 3 * c + 2));
  }
}

namespace {
struct SystemList { std::uint32_t field; int n; std::uint32_t at[13]; };
const SystemList kPlayerLists[] = {
    {0x28, 12, {0xd68, 0x4e0, 0x7ec, 0x924, 0xb94, 0, 0xf3c, 0xfd8, 0x1380, 0x141c, 0x14b8, 0xe04}},
    {0x40, 13, {0x4e0, 0x11ac, 0x1248, 0x12e4, 0x7ec, 0x9c0, 0xc30, 0xf3c, 0xfd8, 0x1380, 0x141c, 0x14b8, 0xe04}},
    {0x2c, 12, {0x9c, 0xccc, 0x57c, 0x888, 0x924, 0xb94, 0xf3c, 0xfd8, 0x1380, 0x141c, 0x14b8, 0xe04}},
    {0x44, 10, {0x444, 0x57c, 0xc30, 0x9c0, 0xf3c, 0xfd8, 0x1380, 0x141c, 0x14b8, 0xe04}},
    {0x30, 6, {0x138, 0x1074, 0xa5c, 0xf3c, 0xea0, 0x618}},
    {0x38, 6, {0x270, 0x1110, 0xaf8, 0xfd8, 0xea0, 0x618}},
    {0x3c, 9, {0x30c, 0x618, 0x6b4, 0x750, 0xccc, 0xea0, 0x141c, 0x14b8, 0xe04}},
    {0x34, 6, {0x1d4, 0x4e0, 0x750, 0x9c0, 0xc30, 0x1380}},
};
const SystemList kOtherLists[] = {
    {0x28, 7, {0x4e0, 0x618, 0x444, 0x7ec, 0x888, 0xa5c, 0x750}},
    {0x3c, 11, {0x57c, 0x6b4, 0x3a8, 0x750, 0xaf8, 0xb94, 0x924, 0x9c0, 0x7ec, 0x888, 0xa5c}},
    {0x38, 6, {0x618, 0x7ec, 0x888, 0xa5c, 0x750, 0x3a8}},
    {0x2c, 11, {0x4e0, 0x57c, 0x7ec, 0x888, 0xa5c, 0x750, 0x3a8, 0xaf8, 0xb94, 0x924, 0x9c0}},
    {0x34, 6, {0xaf8, 0x924, 0x9c0, 0x7ec, 0x888, 0xa5c}},
    {0x30, 9, {0x750, 0x3a8, 0xaf8, 0xb94, 0x924, 0x9c0, 0x7ec, 0x888, 0xa5c}},
};
std::int32_t si32(Mem& m, std::uint32_t a) { return std::int32_t(m.r32(a)); }
}  // namespace

void engineering_lists(Mem& m, Fallback& fb, std::uint32_t rec) {
  const std::uint32_t sys = m.r32(rec + 0x20), ship = m.r32(rec + 0x4c);
  const bool player = ship == 0 || std::int8_t(m.r8(ship + 0x18)) == 2;
  const SystemList* lists = player ? kPlayerLists : kOtherLists;
  const int count = player ? 8 : 6;
  for (int j = 0; j < count; ++j) {
    const SystemList& g = lists[j];
    std::uint32_t list = 0;
    for (int i = 0; i < g.n; ++i) list = list_push_back(m, fb, list, sys + g.at[i]);  // 0x2b4fa
    m.w32(rec + g.field, list);
  }
}

void systems_full(Mem& m, std::uint32_t rec) {
  for (std::uint32_t i = 0; i < m.r32(rec + 0x24); ++i) {
    const std::uint32_t s = m.r32(rec + 0x20) + i * 0x9c;
    m.w32(s + 0x98, m.r32(s + 0x30));
    m.w32(s + 0x90, m.r32(s + 0x30));
  }
}

void engineering_readouts(Mem& m, Fallback& fb, std::uint32_t rec) {
  const std::uint32_t sys = m.r32(rec + 0x20), tbl = m.g(0x161364);
  const std::uint32_t n = m.r32(rec + 0x24);
  if (m.r32(rec + 0x4c) == 0 || rec == m.r32(m.g(0x1896a8))) {
    const double scale = m.rd(m.g(0xf8208)), unit = m.rd(m.g(0xf8210));
    for (std::uint32_t i = 0; i < n; ++i) {
      const std::uint32_t k = i <= 7 ? m.r32(m.g(0x164bac) + 4 * i) : i;
      const std::uint32_t s = sys + k * 0x9c, a = tbl + 2 * i * 0x30, b = tbl + (2 * i + 1) * 0x30;
      m.w32(s + 0x88, b);
      m.w32(s + 0x8c, a);
      m.w32(b + 4, std::uint32_t(truncate_to_int(double(si32(m, s + 0x30)) / double(si32(m, s + 0x38)) * scale)));
      m.w32(b, std::uint32_t(truncate_to_int(double(si32(m, s + 0x34)) / double(si32(m, s + 0x38)) * scale)));
      m.w32(a, std::uint32_t(truncate_to_int(double(si32(m, s + 0x64)) / unit * scale)));
      m.w32(a + 4, std::uint32_t(truncate_to_int(double(si32(m, s + 0x60)) / unit * scale)));
      m.w32(b + 0x2c, s);
      m.w32(a + 0x2c, s);
    }
  } else {
    for (std::uint32_t i = 0; i < n; ++i) {
      m.w32(sys + i * 0x9c + 0x88, 0);
      m.w32(sys + i * 0x9c + 0x8c, 0);
    }
  }
  engineering_lists(m, fb, rec);
  reset_power(m, rec);  // 0x71968
}

void scale_systems(Mem& m, std::uint32_t rec, std::uint32_t type, std::int32_t percent) {
  const float f = float(double(percent) / m.rd(m.g(0xf848c)));
  for (std::uint32_t i = 0; i < m.r32(rec + 0x24); ++i) {
    const std::uint32_t s = m.r32(rec + 0x20) + i * 0x9c;
    if (type != 0x100e && m.r32(s + 0x20) != type) continue;
    m.w32(s + 0x30, std::uint32_t(truncate_to_int(double(si32(m, s + 0x30)) * double(f))));
    m.w32(s + 0x38, std::uint32_t(truncate_to_int(double(si32(m, s + 0x38)) * double(f))));
    m.w32(s + 0x98, m.r32(s + 0x38));
    m.w32(s + 0x60, 0);
  }
}

std::uint32_t make_engineering(Mem& m, Fallback& fb, std::uint32_t ship) {
  bool owned = true;
  std::uint32_t rec;
  auto copy = [&](std::uint32_t d, std::uint32_t src, std::uint32_t n) {  // memcpy 0xb2829
    for (std::uint32_t k = 0; k < n; ++k) m.w8(d + k, m.r8(src + k));
  };
  if (ship == 0 || std::int8_t(m.r8(ship + 0x18)) == 2) {
    if (m.r32(m.g(0x1896a8)) != 0) {
      rec = m.r32(m.g(0x1896a8));
      owned = false;
    } else {
      rec = fb.call(0x276ec, {0xf8, m.g(0xf822b), m.g(0xf8218), 0xef});
      if (rec == 0) fatal(m, fb, 0xf8260, 0xf8235, 0xf8277, 0xf8264, 0xf2, 0xf829b);
    }
    m.w32(rec + 0x50, 2);
    m.w32(rec + 0x24, 0x23);
    if (owned) {
      const std::uint32_t d = fb.call(0x276ec, {0x1554, m.g(0xf82d9), m.g(0xf82c6), 0xf9});
      if (d == 0) fatal(m, fb, 0xf82fe, 0xf82df, 0xf8315, 0xf8302, 0xfa, 0xf8339);
      copy(d, m.g(0x162a28), m.r32(rec + 0x24) * 0x9c);
      m.w32(rec + 0x20, d);
    }
    for (std::uint32_t k = 0;; ++k) {  // strcpy 0xb14f9
      const std::uint8_t c = m.r8(m.g(0xf8358) + k);
      m.w8(rec + k, c);
      if (c == 0) break;
    }
  } else {
    rec = fb.call(0x276ec, {0xf8, m.g(0xf8376), m.g(0xf8363), 0x105});
    if (rec == 0) fatal(m, fb, 0xf839e, 0xf8380, 0xf83b5, 0xf83a2, 0x106, 0xf83d9);
    const std::uint32_t d = fb.call(0x276ec, {0xc30, m.g(0xf840a), m.g(0xf83f7), 0x108});
    if (d == 0) fatal(m, fb, 0xf8432, 0xf8413, 0xf8449, 0xf8436, 0x109, 0xf846d);
    m.w32(rec + 0x50, std::uint32_t(std::int32_t(std::int8_t(m.r8(ship + 0x18)))));
    m.w32(rec + 0x24, 0x14);
    m.w32(rec + 0x20, d);
    copy(d, m.g(0x163f7c), m.r32(rec + 0x24) * 0x9c);
  }
  if (owned) {
    power_readout_init(m, rec, rec + 0x58);  // 0x71eb4
    m.w32(rec + 0x54, 0);
    for (std::uint32_t f = 0xc0; f <= 0xf4; f += 4) m.w32(rec + f, 0);
  }
  if (ship != 0) {
    m.w32(ship + 0x564, rec);
    m.w32(rec + 0x4c, ship);
  } else {
    m.w32(rec + 0x4c, 0);
  }
  systems_full(m, rec);  // 0x76240
  return rec;
}

void cut_systems(Mem& m, std::uint32_t systems, std::uint32_t list, float f) {
  for (std::uint32_t k; (k = m.r32(list)) != 0x23; list += 4) {
    const std::uint32_t s = systems + k * 0x9c;
    const std::int32_t cut = truncate_to_int(double(si32(m, s + 0x98)) * double(f));
    const std::int32_t v = std::int32_t(m.r32(s + 0x98) - std::uint32_t(cut));
    m.w32(s + 0x98, std::uint32_t(v > 0 ? v : 0));
  }
}

void level_systems(Mem& m, std::uint32_t systems, std::uint32_t list, float f) {
  for (std::uint32_t k; (k = m.r32(list)) != 0x23; list += 4) {
    const std::uint32_t s = systems + k * 0x9c;
    const std::int32_t v = truncate_to_int(double(si32(m, s + 0x38)) * double(f));
    m.w32(s + 0x98, std::uint32_t(std::max(v, si32(m, s + 0x90))));
  }
}

void repair_all(Mem& m, std::uint32_t ship) {
  const std::uint32_t rec = m.r32(ship + 0x564);
  for (std::uint32_t i = 0; i < m.r32(rec + 0x24); ++i) {
    const std::uint32_t s = m.r32(rec + 0x20) + i * 0x9c, v = m.r32(s + 0x38);
    for (std::uint32_t f : {0x34u, 0x30u, 0x98u, 0x90u}) m.w32(s + f, v);
    m.w32(s + 0x60, 0);
  }
}

bool run_hook_effects(Mem& m, Fallback& fb, std::uint32_t t) {
  if (t != 0 && m.r32(t + 0xd8) != 0) fb.call(0xa92ee, {t, 0, 0, 0xffffffff, 0xffffffff, 0xffffffff});
  return script_effects(m, fb);  // 0x76ca6
}

void install_space_handlers(Mem& m) {
  auto at = [&](std::uint32_t slot) { return m.r32(m.r32(m.g(0x1896a4)) + slot); };
  auto put = [&](std::uint32_t slot, std::uint32_t off, std::uint32_t fn) { m.w32(at(slot) + off, m.g(fn)); };
  put(0x18, 0x9c4, 0x79164);
  put(0x18, 0xa18, 0x79251);
  for (std::uint32_t off = 0xb14; off <= 0xe08; off += 0x54) put(0x28, off, 0x797b8);
  put(0x58, 0xc64, 0x799fe);
  put(0x58, 0xcb8, 0x79a9b);
  put(0x58, 0xd0c, 0x798ce);
  for (std::uint32_t i = 0; i < 7; ++i) put(0x58, (i + 0x1e) * 0x54 + 0x40, 0x79b53);
  put(0x48, 0xb14, 0x791b3);
  put(0x48, 0xa6c, 0x792a0);
  put(0x48, 0xac0, 0x794a0);
  for (std::uint32_t off = 0xbbc; off <= 0xd0c; off += 0x54) put(0x48, off, 0x79fb9);
  for (std::uint32_t i = 0; i < 6; ++i) {
    const std::uint32_t slot = 0x18 + i * 0x10;
    put(slot, 0x6d0, 0x79bf4);
    put(slot, 0x67c, 0x798b1);
    put(slot, 0x628, 0x7970f);
    put(slot, 0x5d4, 0x796e9);
    put(slot, 0x580, 0x796c8);
    put(slot, 0x8c8, 0x8a7d2);
    put(slot, 0x91c, 0x8a5df);
    put(slot, 0x970, 0x79e7c);
  }
}

std::uint32_t game_clock(Mem& m) { return m.r32(m.g(0x102ac4)); }

void set_clip(Mem& m, Fallback& fb, std::uint32_t a, std::uint32_t b, std::uint32_t c, std::uint32_t d) {
  m.w32(m.g(0x1896b4), a);
  m.w32(m.g(0x1896b8), b);
  m.w32(m.g(0x1896bc), c);
  m.w32(m.g(0x1896c0), d);
  fb.call(0x35064, {m.g(0x1896b4)});
}

void mouse_track_on(Mem& m) {
  m.w32(m.g(0x20fb68), 1);
  m.w32(m.g(0x1595ec), 0);
  m.w32(m.g(0x1595f0), 0);
  m.w16(m.g(0x1595f6), 1);
}

void mouse_track_off(Mem& m) {
  m.w32(m.g(0x20fb68), 0);
  m.w16(m.g(0x1595f6), 0);
}

void clear_target_slot(Mem& m) {
  const std::uint32_t p = m.r32(m.g(0x211340));
  if (p != 0) m.w32(p, 0);  // memset 0xb1560
}

namespace {
// Layout values into the screen tables: table field of [0x1896a4], offset, layout offset (or the value).
struct LayoutCopy { std::uint32_t table, at, from; bool value; };
const LayoutCopy kLayoutCopies[] = {
    {0x8c, 0x38, 0xa4, false},
    {0x8c, 0x3c, 0xa0, false},
    {0x8c, 0x78, 0xac, false},
    {0x8c, 0x7c, 0xa8, false},
    {0x8c, 0x6f8, 0xb4, false},
    {0x8c, 0x6fc, 0xb0, false},
    {0x8c, 0xb8, 0xd0, false},
    {0x8c, 0xbc, 0xd4, false},
    {0x8c, 0xf8, 0xd8, false},
    {0x8c, 0xfc, 0xdc, false},
    {0x8c, 0x138, 0x48, false},
    {0x8c, 0x13c, 0x4c, false},
    {0x8c, 0x178, 0x90, false},
    {0x8c, 0x17c, 0x94, false},
    {0x8c, 0x1b8, 0x50, false},
    {0x8c, 0x1bc, 0x54, false},
    {0x8c, 0x1f8, 0x58, false},
    {0x8c, 0x1fc, 0x5c, false},
    {0x8c, 0x238, 0x60, false},
    {0x8c, 0x23c, 0x64, false},
    {0x8c, 0x278, 0x68, false},
    {0x8c, 0x27c, 0x6c, false},
    {0x8c, 0x2b8, 0x70, false},
    {0x8c, 0x2bc, 0x74, false},
    {0x8c, 0x2f8, 0x78, false},
    {0x8c, 0x2fc, 0x7c, false},
    {0x8c, 0x338, 0x80, false},
    {0x8c, 0x33c, 0x84, false},
    {0x8c, 0x378, 0x88, false},
    {0x8c, 0x37c, 0x8c, false},
    {0x8c, 0x3b8, 0x148, false},
    {0x8c, 0x3bc, 0x144, false},
    {0x8c, 0x3f8, 0xf0, false},
    {0x8c, 0x3fc, 0xec, false},
    {0x8c, 0x438, 0xf8, false},
    {0x8c, 0x43c, 0xf4, false},
    {0x8c, 0x478, 0x98, false},
    {0x8c, 0x47c, 0x9c, false},
    {0x8c, 0x4b8, 0x1c, false},
    {0x8c, 0x4bc, 0x28, false},
    {0x8c, 0x4f8, 0x20, false},
    {0x8c, 0x4fc, 0x2c, false},
    {0x8c, 0x538, 0x24, false},
    {0x8c, 0x53c, 0x30, false},
    {0x8c, 0x578, 0x14, false},
    {0x8c, 0x57c, 0xc, false},
    {0x8c, 0x5b8, 0x18, false},
    {0x8c, 0x5bc, 0x10, false},
    {0x8c, 0x5f8, 0x104, false},
    {0x8c, 0x5fc, 0x100, false},
    {0x8c, 0x638, 0x150, false},
    {0x8c, 0x63c, 0x14c, false},
    {0x8c, 0x678, 0x198, false},
    {0x8c, 0x67c, 0x19c, false},
    {0x8c, 0x6b8, 0x1a0, false},
    {0x8c, 0x6bc, 0x1a4, false},
    {0xa0, 0x38, 0x1c0, false},
    {0xa0, 0x3c, 0x1bc, false},
    {0xa0, 0x90, 0x1c0, false},
    {0xa0, 0x94, 0x1bc, false},
    {0xa0, 0xe8, 0x1c0, false},
    {0xa0, 0xec, 0x1bc, false},
    {0xa0, 0x140, 0x1c0, false},
    {0xa0, 0x144, 0x1bc, false},
    {0xa0, 0x198, 0x1c0, false},
    {0xa0, 0x19c, 0x1bc, false},
    {0xa0, 0x1f0, 0x1c0, false},
    {0xa0, 0x1f4, 0x1bc, false},
    {0xa0, 0x248, 0x1c0, false},
    {0xa0, 0x24c, 0x1bc, false},
    {0x7c, 0x4, 0x124, false},
    {0x7c, 0x8, 0x120, false},
    {0x7c, 0xc, 0x0, true},
    {0x7c, 0x44, 0x13c, false},
    {0x7c, 0x48, 0x138, false},
    {0x7c, 0x4c, 0x1, true},
    {0x7c, 0x84, 0x11c, false},
    {0x7c, 0x88, 0x118, false},
    {0x7c, 0x8c, 0x2, true},
    {0x7c, 0xc4, 0x114, false},
    {0x7c, 0xc8, 0x110, false},
    {0x7c, 0xcc, 0x3, true},
    {0x7c, 0x104, 0x134, false},
    {0x7c, 0x108, 0x130, false},
    {0x7c, 0x10c, 0x4, true},
    {0x7c, 0x144, 0x12c, false},
    {0x7c, 0x148, 0x128, false},
    {0x7c, 0x14c, 0x5, true},
    {0x94, 0x30, 0xc4, false},
    {0x94, 0x34, 0xc8, false},
    {0x94, 0x38, 0xcc, false},
    {0x94, 0x3c, 0x0, true},
    {0x94, 0x70, 0xc4, false},
    {0x94, 0x74, 0xc8, false},
    {0x94, 0x78, 0xcc, false},
    {0x94, 0x7c, 0x1, true},
    {0x94, 0xb0, 0xc4, false},
    {0x94, 0xb4, 0xc8, false},
    {0x94, 0xb8, 0xcc, false},
    {0x94, 0xbc, 0x2, true},
    {0x94, 0xf0, 0xc4, false},
    {0x94, 0xf4, 0xc8, false},
    {0x94, 0xf8, 0xcc, false},
    {0x94, 0xfc, 0x0, true},
    {0x94, 0x130, 0xc4, false},
    {0x94, 0x134, 0xc8, false},
    {0x94, 0x138, 0xcc, false},
    {0x94, 0x13c, 0x1, true},
    {0x94, 0x170, 0xc4, false},
    {0x94, 0x174, 0xc8, false},
    {0x94, 0x178, 0xcc, false},
    {0x94, 0x17c, 0x2, true},
    {0x94, 0x1b0, 0xe0, false},
    {0x94, 0x1b4, 0xe4, false},
    {0x94, 0x1b8, 0xe8, false},
    {0x94, 0x1bc, 0x0, true},
    {0x94, 0x1f0, 0xe0, false},
    {0x94, 0x1f4, 0xe4, false},
    {0x94, 0x1f8, 0xe8, false},
    {0x94, 0x1fc, 0x1, true},
    {0x90, 0x48, 0x44, false},
    {0x90, 0x4c, 0x40, false},
    {0x90, 0x60, 0x3c, false},
    {0x90, 0x64, 0x38, false},
    {0x88, 0x28, 0x0, true},
    {0x88, 0x58, 0x0, true},
    {0x88, 0x88, 0x0, true},
    {0x88, 0xb8, 0x0, true},
    {0x88, 0xe8, 0x0, true},
    {0x88, 0x118, 0x0, true},
    {0x88, 0x148, 0x184, false},
    {0x88, 0x178, 0x184, false},
    {0x78, 0x34, 0x8, false},
    {0x78, 0x50, 0, false},
    {0x78, 0x6c, 0x4, false},
    {0x78, 0x88, 0x10c, false},
    {0x78, 0xa4, 0x108, false},
    {0x78, 0xc0, 0x140, false},
    {0x78, 0xdc, 0x1f4, false},
    {0x78, 0xf8, 0x34, false},
    {0x78, 0x114, 0x1a8, false},
};
}  // namespace

std::uint8_t build_space_panels(Mem& m, Fallback& fb, std::uint32_t esp) {
  const std::uint32_t P = m.r32(m.g(0x1896a4));
  auto tab = [&](std::uint32_t f) { return m.r32(P + f); };
  const std::uint32_t count = esp - 0x10 - 0xc;
  m.w32(count, 0);
  static const std::pair<std::uint32_t, std::uint32_t> kTables[] = {
      {0x90, 0x166934}, {0x8c, 0x166f04}, {0x84, 0x166434}, {0x88, 0x16699c}, {0x80, 0},        {0x7c, 0x166b1c},
      {0x78, 0x167604}, {0x94, 0x166734}, {0x98, 0x166664}, {0x9c, 0x1665d8}, {0xa0, 0x166c9c}};
  for (const auto& t : kTables) m.w32(P + t.first, t.second == 0 ? 0 : m.g(t.second));
  const std::uint32_t sizes[] = {0x2c, 0x2d, 0x22, 0x29, 0x28, 0x23};
  for (std::uint32_t i = 0; i < 6; ++i) m.w32(P + 0x14 + 0x10 * i, sizes[i]);
  for (std::uint32_t i = 0; i < 6; ++i) {
    const std::uint32_t w = fb.call(0x276ec, {m.r32(P + 0x14 + 0x10 * i) * 0x54, m.g(0xfb7e6), m.g(0xfb7d1), 0x3b3});
    m.w32(P + 0x18 + 0x10 * i, w);
    if (w == 0) fatal(m, fb, 0xfb7fc, 0xfb7ed, 0xfb815, 0xfb800, 0x3b6, 0xfb839);
    for (std::uint32_t j = 0; j < m.r32(P + 0x14 + 0x10 * i); ++j) panel_init(m, m.r32(P + 0x18 + 0x10 * i) + j * 0x54);  // 0x28834
  }
  const std::uint32_t layout = tab(0xc);
  for (const LayoutCopy& c : kLayoutCopies) m.w32(tab(c.table) + c.at, c.value ? c.from : m.r32(layout + c.from));
  const std::uint32_t text = fb.call(0x276ec, {0x3b1, m.g(0xfb85d), m.g(0xfb848), 0x467});
  for (std::uint32_t j = 0; j < 0x15; ++j) m.w32(tab(0x84) + j * 0x14 + 0x10, text + j * 0x2d);
  m.w32(tab(0x98) + 0x98, m.r32(layout + 0x17c));
  m.w32(tab(0x98) + 0x9c, m.r32(layout + 0x180));
  const std::uint32_t ships = m.r32(m.g(0x211380));
  m.w32(tab(0x98) + 0xa0, ships != 0 && m.r32(ships + 0xc) != 0 ? m.r32(ships + 0xc) : 0);
  const std::uint32_t fonts = tab(0xa4);
  std::uint32_t i = 0;
  for (; i < 6; ++i) {
    const std::uint32_t panel = P + 0x14 + 0x10 * i;
    m.w32(count, 0);
    m.w8(tab(0x7c) + (i << 6), 0);
    add_buttons(m, panel, 0, 1, count);
    add_labels(m, panel, 0, 5, count);
    add_sliders(m, panel, 0, 7, count);
    for (std::uint32_t b : {0xfu, 0x10u, 0x11u, 0xeu, 0x18u}) add_button(m, panel, b, count);
    add_drop_areas(m, panel, 0, 4, count);
    add_buttons(m, panel, 0x19, 0x1a, count);
    add_button(m, panel, 0x1b, count);
    const std::uint32_t w = m.r32(panel + 4);
    m.w32(w + 0x660, m.r32(fonts));
    m.w32(w + 0x24, m.r32(fonts + 8));
    m.w32(w + 0x564, 0);
    m.w32(w + 0x5b8, 0);
    m.w32(w + 0x8ac, m.r32(fonts));
    m.w32(w + 0x900, m.r32(fonts));
  }
  const std::uint32_t p0 = P + 0x14, p1 = P + 0x24, p2 = P + 0x34, p3 = P + 0x44, p4 = P + 0x54, p5 = P + 0x64;
  m.w32(count, 0x1d);
  add_buttons(m, p0, 2, 3, count);
  add_lists(m, p0, 0, 5, count);
  add_frame(m, p0, 9, count);
  add_areas(m, p0, 0xa, 0xf, count);
  for (std::uint32_t k = 0; k < 6; ++k) system_gauge(m, tab(0x88) + 0x30 * k, 0xd + k, 0xfbf26);  // 0x888b2
  m.w32(count, 0x1d);
  add_frame(m, p1, 1, count);
  add_area(m, p1, 9, count);
  add_frame(m, p1, 2, count);
  add_frame(m, p1, 3, count);
  add_buttons(m, p1, 4, 0xd, count);
  add_lists(m, p1, 6, 7, count);
  system_gauge(m, tab(0x88) + 0x120, 0x13, 0xfbce8);  // 0x86f39
  system_gauge(m, tab(0x88) + 0x150, 0x14, 0xfbce8);
  ring_widgets(m, p1, 0x21, 0x2a);
  m.w32(count, 0x1d);
  add_meter(m, p2, 1, count);
  add_frame(m, p2, 4, count);
  add_drop_areas(m, p2, 5, 7, count);
  m.w32(count, 0x1d);
  add_frame(m, p3, 5, count);
  add_frame(m, p3, 6, count);
  for (std::uint32_t b : {0x12u, 0x13u, 0x14u}) add_button(m, p3, b, count);
  add_picture(m, p3, 0, count);
  m.w8(m.r32(P + 0x18 + 0x10 * i) + 0xb54, m.r8(P + 0x75));
  add_hotspots(m, p3, 0, 4, count);
  add_frame(m, p3, 8, count);
  m.w32(tab(0x48) + 0xaf8, m.r32(fonts + 0x18));
  ring_widgets(m, p3, 0x23, 0x27);
  m.w32(count, 0x1d);
  add_frame(m, p4, 7, count);
  add_toggles(m, p4, 0, 6, count);
  add_buttons(m, p4, 0x15, 0x17, count);
  m.w32(count, 0x1d);
  add_meter(m, p5, 0, count);
  add_frame(m, p5, 4, count);
  add_drop_areas(m, p5, 5, 8, count);
  install_space_handlers(m);  // 0x78e8c
  for (std::uint32_t j = 0; j < 5; ++j) m.w8(m.r32(tab(0x48) + (j + 0x23) * 0x54 + 0x20), 0);
  return 1;
}

std::uint32_t load_encounters(Mem& m, Fallback& fb, std::int32_t mission, std::uint32_t esp) {
  const std::uint32_t ebp = esp - 0x10, name = ebp - 0x130, size = ebp - 0x30;
  const std::uint32_t data = m.r32(m.g(0x2115b8));
  std::uint32_t list = 0;
  if (mission < 10 && mission != 0) {
    fb.call(0xb0b03, {name, m.g(0xfee83), std::uint32_t(mission)});
    m.w32(data + 0xd0, fb.call(0x2160c, {name, size}));
    if (m.r32(data + 0xd0) == 0) fatal(m, fb, 0xfeeae, 0xfee8e, 0xfeec7, 0xfeeb2, 0xd0, 0xfeeeb);
    const std::uint32_t t = m.r32(data + 0xd0);
    for (std::int32_t i = 0; i < std::int32_t(std::int16_t(m.r16(t))); ++i) {
      const std::uint32_t at = t + 6 + 8 * std::uint32_t(i);
      m.w32(at, t + m.r32(at));
    }
    fb.call(0xb0b03, {name, m.g(0xfef0b), std::uint32_t(mission)});
    m.w32(data + 0xdc, fb.call(0x2160c, {name, data + 0xe0}));
    if (m.r32(data + 0xdc) == 0) fatal(m, fb, 0xfef30, 0xfef19, 0xfef49, 0xfef34, 0xdc, 0xfef6d);
  }
  fb.call(0xb0b03, {name, m.g(0xfef84), std::uint32_t(mission)});
  const std::uint32_t ships = fb.call(0x2160c, {name, size});
  if (ships == 0) fatal(m, fb, 0xfefb2, 0xfef93, 0xfefcb, 0xfefb6, 0xe3, 0xfefef);
  fb.call(0xb0b03, {name, m.g(0xff00e), std::uint32_t(mission)});
  const std::uint32_t groups = fb.call(0x2160c, {name, size});
  if (groups != 0) {
    const std::uint32_t end = groups + m.r32(size);
    for (std::uint32_t g = groups; g < end; g += 0x1b) {
      const std::uint32_t gid = m.r32(g + 2);
      if (gid == 0xffffffff) break;  // the original would loop here for ever
      fb.call(0xb0b03, {name, m.g(0xff01d), std::uint32_t(mission), gid});
      const std::uint32_t members = fb.call(0x2160c, {name, size});
      if (members == 0) {
        fatal(m, fb, 0xff0cb, 0xff0b2, 0xff0e4, 0xff0cf, 0x132, 0xff108);
        continue;
      }
      const std::uint32_t mend = members + m.r32(size);
      std::uint32_t n = 0;
      for (std::uint32_t p = members; p < mend && m.r32(p + 2) != 0xffffffff; p += 0x128) ++n;
      const std::uint32_t r = fb.call(0x276ec, {(n << 2) + 0x30, m.g(0xff043), m.g(0xff02e), 0x109});
      if (r == 0) fatal(m, fb, 0xff05f, 0xff049, 0xff078, 0xff063, 0x10c, 0xff09c);
      const std::uint32_t s = ships + gid * 0x2d;
      m.w32(r, gid);
      m.w32(r + 4, n);
      m.w16(r + 8, m.r16(s + 6));
      m.w32(r + 0xc, m.r32(s + 8));
      m.w8(r + 0x10, m.r8(s + 0xc));
      m.w32(r + 0x14, m.r32(s + 0xd));
      m.w32(r + 0x18, m.r32(s + 0x11));
      m.w32(r + 0x1c, std::uint32_t(std::int32_t(std::int16_t(m.r16(s + 0x15)))));
      m.w32(r + 0x20, std::uint32_t(std::int32_t(std::int16_t(m.r16(s + 0x17)))));
      m.w16(r + 0x24, m.r16(s));
      m.w16(r + 0x26, m.r16(s + 2));
      m.w8(r + 0x28, m.r8(s + 4));
      m.w8(r + 0x29, m.r8(s + 5));
      m.w8(r + 0x2a, m.r8(s + 0x19));
      std::uint32_t k = 0;
      for (std::uint32_t p = members; p < mend && m.r32(p + 2) != 0xffffffff; p += 0x128) m.w32(r + 0x2c + 4 * k++, m.r32(p + 2));
      list = list_push_back(m, fb, list, r);  // 0x2b4fa
      fb.call(0x21655, {members});
    }
    fb.call(0x21655, {groups});
  } else {
    fatal(m, fb, 0xff138, 0xff121, 0xff151, 0xff13c, 0x13a, 0xff175);
  }
  fb.call(0x21655, {ships});
  return list;
}

void new_ship_lists(Mem& m, Fallback& fb, std::uint32_t esp) {
  if (m.r32(m.g(0x211380)) != 0) fb.call(0x27714, {m.r32(m.g(0x211380)), m.g(0xfce4d), 0x4e9});
  m.w32(m.g(0x211380), fb.call(0x276ec, {0x40, m.g(0xfce77), m.g(0xfce62), 0x4eb}));
  if (m.r32(m.g(0x211380)) == 0) fatal(m, fb, 0xfce8d, 0xfce7e, 0xfcea6, 0xfce91, 0x4ec, 0xfceca);
  if (m.r32(m.g(0x211384)) != 0) {
    list_free_all(m, fb, m.r32(m.g(0x211384)), m.g(0x27714));  // 0x2b5fd
    m.w32(m.g(0x211384), 0);
  }
  m.w32(m.g(0x211384), load_encounters(m, fb, 0x10, esp - 0x10 - 4 - 4));  // 0xa0da4
  if (m.r32(m.g(0x211384)) == 0) fatal(m, fb, 0xfcf07, 0xfced9, 0xfcf20, 0xfcf0b, 0x4f7, 0xfcf44);
  const std::uint32_t l = m.r32(m.g(0x211380));
  m.w32(l + 0x3c, 0xffffffff);
  m.w32(l + 0x30, 0);
  m.w32(l + 0x34, 0);
  m.w32(l + 0x38, 0);
}

std::uint32_t str_dup(Mem& m, Fallback& fb, std::uint32_t s) {
  const std::uint32_t n = str_len(m, s);
  const std::uint32_t d = fb.call(0x276ec, {n + 1, m.g(0xf2701), m.g(0xf26fb), 0});
  for (std::uint32_t k = 0; k <= n; ++k) m.w8(d + k, m.r8(s + k));
  return d;
}

namespace {
void str_copy(Mem& m, std::uint32_t d, std::uint32_t s) {  // 0xb14f9
  for (std::uint32_t k = 0;; ++k) {
    const std::uint8_t c = m.r8(s + k);
    m.w8(d + k, c);
    if (c == 0) break;
  }
}
void str_cat(Mem& m, std::uint32_t d, std::uint32_t s) { str_copy(m, d + str_len(m, d), s); }  // 0xb151e
std::uint32_t float_max3(Mem& m, std::uint32_t v) {  // the larger of v[0], v[1], then of that and v[2] (bits)
  const float a = m.rf(v), b = m.rf(v + 4);
  const std::uint32_t ab = a > b ? m.r32(v) : m.r32(v + 4);
  float t;
  const std::uint32_t abits = ab;
  std::memcpy(&t, &abits, 4);
  return t > m.rf(v + 8) ? ab : m.r32(v + 8);
}
}  // namespace

std::uint32_t create_ship(Mem& m, Fallback& fb, std::int32_t kind, std::uint32_t flags, std::uint32_t tactics,
                          std::uint32_t shield, std::uint32_t esp) {
  const std::uint32_t ebp = esp - 0x10, inner = ebp - 0xbc;
  const std::uint32_t mtl = ebp - 0x2c, mtr = ebp - 0x3c, dv = ebp - 0x4c, dr = ebp - 0x5c, dmg = ebp - 0x6c,
                      bin = ebp - 0x80, pic = ebp - 0xac;
  const std::uint32_t k = std::uint32_t(kind);
  if (kind <= -1 || kind >= 0xb) fatal(m, fb, 0xfc999, 0xfc988, 0xfc9b2, 0xfc99d, 0x16e, 0xfc9d6);
  const std::uint32_t base = m.r32(m.g(0x167ff0) + 4 * k);
  const std::uint32_t names[] = {mtl, mtr, dv, dr, dmg};
  const std::uint32_t ext[] = {0xfc9e7, 0xfc9ec, 0xfc9f1, 0xfc9f6, 0xfc9fb};
  for (std::uint32_t n : names) str_copy(m, n, base);
  for (int i = 0; i < 5; ++i) str_cat(m, names[i], m.g(ext[i]));
  if (kind == 10 && m.r8(m.g(0x211400)) != 0) m.w8(mtl, m.r8(m.g(0x211400)));
  if (tactics == 0 && (flags & 0x4000) != 0) {
    str_copy(m, bin, base);
    str_cat(m, bin, m.g(0xfca00));
    tactics = bin;
    m.w32(esp + 0xc, bin);
  }
  const std::uint32_t ship = fb.call(0x276ec, {0x7ec, m.g(0xfca1a), m.g(0xfca05), 0x18b});
  if (ship == 0) fatal(m, fb, 0xfca3a, 0xfca21, 0xfca53, 0xfca3e, 0x18c, 0xfca77);
  str_copy(m, ship, base);
  m.w32(ship + 0xc4, ship + 0x48);
  const std::uint32_t models = fb.call(0x276ec, {0xd0, m.g(0xfcaa5), m.g(0xfca90), 0x194});
  std::uint32_t model = load_model(m, fb, inner - 8, dv);  // 0xba4a4
  if (model == 0) fatal(m, fb, 0xfcac7, 0xfcaad, 0xfcae0, 0xfcacb, 0x19f, 0xfcb04);
  m.w32(models, m.r32(m.g(0x167f98) + 8 * k));
  m.w32(models + 4, m.r32(m.g(0x211388)));
  m.w32(models + 8, model);
  model = (flags & 0x8000) != 0 ? load_model(m, fb, inner - 8, dr) : 0;
  int levels;
  if (model == 0) {
    m.w32(models + 0x34, 0x3e800);
    m.w32(models + 0x38, m.r32(m.g(0x211388)));
    m.w32(models + 0x3c, m.r32(models + 8));
    for (std::uint32_t f : {0x68u, 0x6cu, 0x70u}) m.w32(models + f, 0);
    levels = 2;
  } else {
    m.w32(models + 0x34, m.r32(m.g(0x167f9c) + 8 * k));
    m.w32(models + 0x38, m.r32(m.g(0x211388)));
    m.w32(models + 0x3c, model);
    m.w32(models + 0x68, 0x3e800);
    m.w32(models + 0x6c, m.r32(m.g(0x211388)) | 0x3b00);
    m.w32(models + 0x70, model);
    for (std::uint32_t f : {0x9cu, 0xa0u, 0xa4u}) m.w32(models + f, 0);
    levels = 3;
  }
  m.w32(m.r32(ship + 0xc4) + 0x18, models);
  auto lod = [&](std::uint32_t f) { return m.r32(m.r32(m.r32(ship + 0xc4) + 0x18) + f); };
  load_materials(m, fb, inner - 0xc, lod(8), mtl);  // 0xbaacc
  load_materials(m, fb, inner - 0xc, lod(0x3c), (flags & 0x8000) != 0 ? mtr : mtl);
  if (levels == 3) load_materials(m, fb, inner - 0xc, lod(0x70), mtr);
  if ((flags & 0x800) != 0) {
    m.w32(ship + 0x118, m.r32(find_model(m, mtl) + 0x54));  // 0xbb1c4
    m.w32(ship + 0x11c, load_texture_set(m, fb, dmg, inner - 8));  // 0x7aa35
  } else {
    m.w32(ship + 0x118, 0);
  }
  m.w8(ship + 0x18, std::uint8_t(kind));
  for (std::uint32_t f : {0x138u, 0x13cu, 0x140u, 0x190u}) m.w32(ship + f, 0);
  const float size = float(std::int32_t(m.r32(m.g(0x16808c) + 4 * k)));
  m.wf(ship + 0x1a8, size);
  m.wf(ship + 0x1ac, size);
  for (std::uint32_t f : {0x194u, 0x198u, 0x19cu, 0x1a0u, 0x1a4u, 0x1b4u, 0x1b8u, 0x1bcu, 0x1c0u}) m.w32(ship + f, 0);
  m.w8(ship + 0x1c4, 0);
  m.w32(ship + 0x7e4, 0);
  m.w32(ship + 0x7e8, 0);
  m.w32(ship + 0x54c, 0);
  for (std::uint32_t i = 0; i < 0x3c; ++i) m.w8(ship + 0x7a8 + i, 0);  // memset 0xb1560
  m.w32(ship + 0x18c, 0);
  for (std::uint32_t i = 0; i < 0x2d0; ++i) m.w8(ship + 0x1c8 + i, 0);
  for (std::uint32_t i = 0; i < 0x60; ++i) m.w8(ship + 0x4c8 + i, 0);
  m.w32(ship + 0x24, 0);
  const std::uint32_t box = lod(8) + 0x10;
  m.w32(ship + 0x2c, float_max3(m, box));
  m.w32(ship + 0x30, m.r32(box));
  m.w32(ship + 0x34, m.r32(box + 4));
  m.w32(ship + 0x38, m.r32(box + 8));
  make_engineering(m, fb, ship);  // 0x70513
  if (m.r32(ship + 0x564) == 0) fatal(m, fb, 0xfcb3c, 0xfcb1e, 0xfcb55, 0xfcb40, 0x223, 0xfcb79);
  engineering_readouts(m, fb, m.r32(ship + 0x564));  // 0x70220
  m.w32(ship + 0x704, create_entity(m, fb, inner - 8, m.g(0xfcb97)));  // 0x95298
  if (m.r32(ship + 0x704) == 0) fatal(m, fb, 0xfcbb9, 0xfcb9e, 0xfcbd2, 0xfcbbd, 0x22a, 0xfcbf6);
  auto picture = [&](std::uint32_t from, std::uint8_t bit) {
    str_copy(m, pic, m.r32(m.g(from)));
    if ((m.r8(m.g(0x168020) + 8 * k) & bit) != 0) m.w8(pic, m.r8(m.g(0x16801c) + 8 * k));
  };
  picture(0x168074, 1);
  m.w8(m.g(0xfcc11) + 7, std::uint8_t(shield + 0x31));
  m.w32(ship + 0x70c, create_entity(m, fb, inner - 8, m.g(0xfcc11)));
  if (m.r32(ship + 0x70c) == 0) fatal(m, fb, 0xfcc32, 0xfcc1a, 0xfcc4b, 0xfcc36, 0x23e, 0xfcc6f);
  load_shield_anim(m, fb, ship, pic, inner - 0xc);  // 0x93a0d
  picture(0x16807c, 4);
  if ((flags & 0x400) != 0) make_phaser_emitter(m, fb, ship, pic, inner - 0xc);  // 0x85b38
  picture(0x168078, 2);
  if ((flags & 0x200) != 0) make_phaser_banks(m, fb, ship, pic, inner - 0xc);  // 0x882a1
  if (tactics != 0 && m.r8(tactics) != 0) attach_tactics(m, fb, ship, tactics);  // 0x7cfdf
  {  // strncpy 0xb2daa
    std::uint32_t d = m.r32(ship + 0x564), src = base, n = 0x19;
    for (; n != 0 && m.r8(src) != 0; --n) m.w8(d++, m.r8(src++));
    for (; n != 0; --n) m.w8(d++, 0);
  }
  m.w32(ship + 0x28, flags);
  if ((m.r8(ship + 0x2b) & 8) != 0) fb.call(0x27eac, {m.g(0xfcc87), ship});
  m.w32(ship + 0xc8, kind == 2 ? 4 : 1);
  m.w32(ship + 0xcc, 0);
  for (std::uint32_t i = 0; i < 0x40; ++i) m.w8(ship + 0xd0 + i, 0);
  picture(0x168080, 8);
  m.w32(ship + 0x120, fb.call(0x21f54, {pic, 0, 0}));
  picture(0x168084, 0x10);
  m.w32(ship + 0x124, fb.call(0x21f54, {pic, 0, 0}));
  if (kind == 9) default_submeshes(m, ship);  // 0x7cd62
  return ship;
}

namespace {
float as_float(std::uint32_t b) { float f; std::memcpy(&f, &b, 4); return f; }
std::uint32_t float_bits(float f) { std::uint32_t b; std::memcpy(&b, &f, 4); return b; }
}  // namespace

void setup_encounter(Mem& m, Fallback& fb, std::uint32_t screen, std::uint32_t esp) {
  const std::uint32_t ebp = esp - 0x10, inner = ebp - 0x88;
  const std::uint32_t flags_at = ebp - 0x20, heading_at = ebp - 0x10, pos = ebp - 0x68, text = ebp - 0x44;
  const std::uint32_t cam_x = ebp - 0x80, cam_y = ebp - 0x7c, cam_z = ebp - 0x78, lift = ebp - 0x30;
  m.w32(flags_at, 0);
  m.w32(m.g(0x166430), screen);
  const std::uint32_t L = m.r32(m.g(0x211380));
  if (L == 0 || m.r32(m.g(0x211384)) == 0) return;
  for (std::uint32_t i = 0; i < 0x34; ++i) m.w8(m.g(0x21138c) + i, 0);  // memset 0xb1560
  auto find = [&](std::uint32_t& rec) {
    for (std::uint32_t n = m.r32(m.g(0x211384)); n != 0; n = m.r32(n + 8)) {
      rec = m.r32(n);
      if (m.r32(rec) == screen) return true;
    }
    return false;
  };
  std::uint32_t enc = m.r32(ebp - 0x3c);
  if (!find(enc)) {
    fb.call(0x27eac, {m.g(0xfcf87)});
    fb.call(0x27eac, {m.g(0xfcf9d)});
    fb.call(0xb0b03, {text, m.g(0xfcfb2), screen});
    // sscanf 0xb5935(text, "%x", &screen): the decimal digits read again as hexadecimal
    std::uint32_t p = text, v = 0;
    while (m.r8(p) == ' ' || (m.r8(p) >= 9 && m.r8(p) <= 13)) ++p;
    bool neg = false, any = false;
    if (m.r8(p) == '-' || m.r8(p) == '+') neg = m.r8(p++) == '-';
    for (;; ++p) {
      const std::uint8_t c = m.r8(p);
      std::uint32_t d;
      if (c >= '0' && c <= '9') d = c - '0';
      else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
      else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
      else break;
      v = v * 16 + d;
      any = true;
    }
    if (any) {
      screen = neg ? 0u - v : v;
      m.w32(esp + 4, screen);
    }
    if (!find(enc)) return;
  }
  m.w32(L + 0x30, 0);
  m.w32(L + 0x34, 0);
  m.w32(L + 0x38, 0);
  if (m.r32(L) != 0) place_blips(m);  // 0x962ea
  const std::uint32_t scan = play_sound(m, fb, m.g(0xfcfb8), 5, 8, 0, game_clock(m));  // 0x74bb4 "SCANN.MAC"
  const std::uint32_t count = m.r32(enc + 4);
  std::uint32_t made = 0, slot = 0;
  m.w8(m.g(0x167f90), 1);
  for (std::uint32_t i = 0; i < count; ++i) {
    m.w32(flags_at, 0);
    const std::uint32_t r = fb.call(0xa908e, {m.r32(enc + 0x2c + 4 * i)});
    const std::int32_t kind = ship_kind_of(m, r + 0x48, flags_at);  // 0x964d2
    const std::uint32_t id = m.r32(r);
    if (id == 0x103401 || id == 0x103405 || id == 0x103406) m.w8(m.g(0x167f90), 0);
    if (kind == -2) {
      const std::uint32_t f = m.r32(flags_at);
      if (f == 0x40000) { m.w32(L + 0x30, r); continue; }
      if (f == 0x20000) { m.w32(L + 0x38, r); continue; }
      if (f == 0x10000) {
        m.w32(L + 0x34, r);
        m.w32(m.r32(m.g(0x2115b8)) + 0xc, r);
        continue;
      }
    }
    if (kind == -1 || kind >= 0xb) continue;
    if ((m.r8(r + 4) & 0x20) == 0) continue;
    const std::uint32_t tactics = lookup_1680b8(m, r);  // 0x96723
    if (kind > -1 && kind < 0xb) m.w32(m.g(0x21138c) + 4 * std::uint32_t(kind), m.r32(m.g(0x21138c) + 4 * std::uint32_t(kind)) + 1);
    if (kind == 2) {
      if (m.r32(L + 0x10) != 0) {
        fb.call(0x27eac, {m.g(0xfcfc2), m.r32(esp + 4)});
      } else {
        m.w32(flags_at, 0xde00);
        const std::uint32_t s = create_ship(m, fb, 2, 0xde00, tactics, 0, inner - 0x14);  // 0x93ac8
        m.w32(L + 0xc, s);
        m.w32(s + 0x1c, 0);
        m.w32(L + 0x10, s);
        if (std::int16_t(m.r16(r + 0xe)) != -1)
          m.w32(heading_at, std::uint32_t(truncate_to_int(double(std::int16_t(m.r16(r + 0xe))) / m.rd(m.g(0xfcff3)) * m.rd(m.g(0xfcffb)))));
        turn_ship(m, s, m.r32(heading_at), 0, 0);  // 0x94c31
        const double radius = double(m.rf(s + 0x2c));
        std::uint64_t bits;
        std::memcpy(&bits, &radius, 8);
        fb.call(0x27eac, {m.g(0xfd003), std::uint32_t(bits), std::uint32_t(bits >> 32)});
        slot = 0;
      }
    } else {
      const std::uint32_t s = create_ship(m, fb, kind, m.r32(flags_at), tactics, made, inner - 0x14);
      m.w32(L + 4, s);
      m.w32(s + 0x1c, made);
      m.w32(L + 0x10 + 4 * made, s);
      const float f1 = float((double(m.rf(s + 0x30)) + double(m.rf(s + 0x34)) + double(m.rf(s + 0x38))) / m.rd(m.g(0xfd00f)));
      const float f = float(double(f1) / m.rd(m.g(0xfd017)));
      scale_model(m, m.r32(m.r32(s + 0x704) + 0xb0), f);  // 0x96c73
      scale_model(m, m.r32(m.r32(s + 0x70c) + 0xb0), f);
      slot = made;
      repair_all(m, m.r32(L + 4));  // 0x76aea
      switch (kind) {
        case 4: if (m.r8(m.g(0x167f90)) != 0) sound_by_id(m, fb, 0x38, 0); break;
        case 0: if (m.r8(m.g(0x167f90)) != 0) sound_by_id(m, fb, 0x39, 0); break;
        case 5: sound_by_id(m, fb, 0x3a, 0); break;
        case 7: sound_by_id(m, fb, 0x3b, 0); break;
        case 3: case 9: sound_by_id(m, fb, 0x3c, 0); break;
        case 1: sound_by_id(m, fb, 0x3d, 0); break;
        default: break;
      }
    }
    const std::uint32_t s = m.r32(L + 0x10 + 4 * slot);
    if (std::int16_t(m.r16(r + 0xe)) != -1)
      m.w32(heading_at, std::uint32_t(truncate_to_int(double(std::int16_t(m.r16(r + 0xe))) / m.rd(m.g(0xfd01f)) * m.rd(m.g(0xfd027)))));
    turn_ship(m, s, m.r32(heading_at), 0, 0);
    m.wf(pos, float(std::int32_t(m.r32(r + 0x10) * 10)));
    m.wf(pos + 4, float(std::int32_t(m.r32(r + 0x14) * 10)));
    m.wf(pos + 8, float(std::int32_t(m.r32(r + 0x18) * 10)));
    if (kind == 2) {
      const double k = double(m.rf(m.g(0xfd02f)));
      m.wf(cam_x, float(double(m.rf(pos)) * k));
      m.wf(cam_y, float(double(m.rf(pos + 4)) * k));
      m.wf(cam_z, float(double(m.rf(pos + 8)) * k));
      const std::uint32_t box = m.r32(m.r32(m.r32(s + 0xc4) + 0x18) + 8) + 0x10;
      m.wf(lift, float(double(as_float(float_max3(m, box))) * double(m.rf(m.g(0xfd033)))));
    }
    place_ship(m, s, pos);  // 0x94bc4
    m.w32(s + 0x14, m.r8(r + 0x5c) != 0 ? str_dup(m, fb, r + 0x5c) : 0);  // 0x27a08
    const std::int32_t level = std::int8_t(m.r8(r + 8));
    if (level > 0 && level < 6) {
      m.w32(s + 0x3c, std::uint32_t(level - 1));
      if (slot == 0) choose_power_level(m, fb, std::int32_t(m.r32(s + 0x3c)), inner - 8);  // 0x7a025
    } else if (slot == 0) {
      m.w32(m.g(0x210d5c), 0);
    } else {
      m.w32(s + 0x3c, 0);
    }
    const std::int32_t fade = std::int16_t(m.r16(r + 0xa));
    if (fade != -1 && fade != 0) {
      set_fade(m, s, 0x4000);  // 0x7c71b
      m.w32(s + 0x7c0, m.r32(m.g(0x159554)) + std::uint32_t(fade * 0x123));
      m.w32(s + 0x7b8, m.r32(m.g(0x159554)) + std::uint32_t(fade * 0x91));
      if (fade < 2) sound_later(m, fb, 0x3f, 0x123, 0);  // 0x7515c
    } else {
      m.w32(s + 0x110, 0);
    }
    std::int32_t power;
    if (m.r32(r + 0x44) != 0) {
      const std::uint32_t b = m.r8(m.r32(r + 0x44) + 8);
      const float q = float(double(b) / m.rd(m.g(0xfd037)));
      m.w32(s + 0x40, std::uint32_t(truncate_to_int(double(b) * double(q))));
      m.w32(s + 0x44, 0x64);
      power = std::int32_t(m.r8(m.r32(r + 0x44) + 6));
    } else {
      m.w32(s + 0x40, 0x32);
      m.w32(s + 0x44, 0x64);
      power = 0x64;
    }
    if (kind != 2) {
      const std::uint32_t d = m.r32(m.g(0x18955c));
      if (d == 0) power >>= 1;
      else if (d == 2) power <<= 1;
      if (power != 0x64) {
        scale_systems(m, m.r32(s + 0x564), 0x100e, power);  // 0x708ba
        fb.call(0x27eac, {m.g(0xfd03f), std::uint32_t(power)});
      }
    }
    if (m.r32(r + 0xe0) != 0) ship_slots(m, s, m.r32(r + 0xe0));  // 0x96267
    m.w32(m.r32(s + 0x564) + 0xd0, std::uint32_t(std::int32_t(std::int8_t(m.r8(r + 0x31)))));
    m.w32(m.r32(s + 0x564) + 0xd4, std::uint32_t(std::int32_t(std::int8_t(m.r8(r + 0x32)))));
    m.w32(s + 0xcc, r);
    ++made;
    fb.call(0x234a4, {});
  }
  play_sound(m, fb, scan, 6, 8, 0, game_clock(m));
  m.w32(L, made);
  for (std::uint32_t i = 1; i < made; ++i) m.w32(m.r32(L + 0x10 + 4 * i) + 0x548, m.r32(L + 0xc));
  if (m.r32(L + 0x10) == 0) fatal(m, fb, 0xfd076, 0xfd056, 0xfd08f, 0xfd07a, 0x680, 0xfd0b3);
  fb.call(0x234a4, {});
  set_3d_palette(m, fb, m.r32(m.r32(m.r32(m.r32(m.r32(L + 0xc) + 0xc4) + 0x18) + 8)));  // 0xc00c8
  fb.call(0x234a4, {});
  const std::uint32_t C = m.r32(m.g(0x211344));
  m.w32(C + 0x1c, m.r32(cam_x));
  m.wf(C + 0x20, float(double(m.rf(cam_z)) - double(m.rf(lift))));
  m.wf(C + 0x24, -m.rf(cam_y));
  set_camera_position(m, C + 0x1c);  // 0xb96b0
  m.w32(C + 4, 0);
  m.w32(C + 8, 0);
  m.w32(C + 0xc, 0);
  set_camera_angles(m, 0, 0, 0, true);  // 0xb96f8
  m.w32(C, 0);
  print_ships(m, fb);  // 0x9640a
  if (m.r32(L + 0x30) != 0) run_hook_effects(m, fb, m.r32(L + 0x30));  // 0x7696e
  engage(m, fb, 2);  // 0x97545
  const std::uint32_t P = m.r32(m.g(0x1896a4));
  if (m.r32(P) == 0) {
    for (std::uint32_t j = 0; j < 5; ++j) m.w8(m.r32(m.r32(P + 0x48) + (j + 0x23) * 0x54 + 0x20), 0);
    m.w8(m.r32(m.r32(P + 0x48) + (m.r32(m.g(0x210d5c)) + 0x23) * 0x54 + 0x20), 1);
  }
  if (m.r32(L + 0xc) != 0) m.w32(m.r32(L + 0xc) + 0x7b8, m.r32(m.g(0x159554)) + 0x369);
}

void load_options(Mem& m, Fallback& fb, std::uint32_t esp) {
  const std::uint32_t ebp = esp - 0x10, path = ebp - 0x110, text = ebp - 0x210, magic = ebp - 0xc;
  bool bad = false;
  fb.call(0xb0b03, {path, m.g(0xfd69c), m.g(0x189560)});
  const std::uint32_t f = fb.call(0xb0d1e, {path, m.g(0xfd6b3)});
  if (f != 0) {
    fb.call(0xb0dcd, {magic, 4, 1, f});
    if (m.r32(magic) != 0x41322314) {
      bad = true;
    } else {
      fb.call(0xb0dcd, {m.g(0x211488), 4, 1, f});
      fb.call(0xb0dcd, {m.g(0x168384), 4, 1, f});
      fb.call(0xb0dcd, {m.g(0x21148c), 4, 1, f});
      fb.call(0xb0dcd, {m.g(0x211484), 4, 1, f});
      fb.call(0xb0dcd, {m.g(0x211404), 4, 0x10, f});
      fb.call(0xb0dcd, {magic, 4, 1, f});
      if (m.r32(magic) != 0x41322314) bad = true;
    }
    fb.call(0xb0f7e, {f});
  }
  if (bad) {
    fb.call(0xb0b03, {text, m.literal(0xfd6b6), path});
    fb.call(0x27eac, {m.g(0xfd6eb), text});
    fb.call(0x27eac, {m.g(0xfd701), m.g(0xfd6ef), 0x6d7});
    const std::uint32_t r = fb.call(0x12e60, {});
    fb.call(0x1422c, {0, text, r});
  }
  m.w32(m.g(0x210e08), m.r32(m.g(0x211488)));
  m.w32(m.g(0x210e48), m.r32(m.g(0x168384)) == 0 ? 1 : 0);
  m.w32(m.g(0x211388), m.r32(m.g(0x21148c)));
  const std::uint32_t L = m.r32(m.g(0x211380));
  for (std::uint32_t i = 0; i < m.r32(L); ++i)
    m.w32(m.r32(m.r32(m.r32(L + 0x10 + 4 * i) + 0xc4) + 0x18) + 4, m.r32(m.g(0x21148c)));
}

void release_bridge_sounds(Mem& m, Fallback& fb, std::int16_t mode) {
  auto drop = [&](std::uint32_t h) {
    if (h != 0) fb.call(0x279d0, {fb.call(0x240f2, {h, 0})});
  };
  static const std::uint32_t kExtra[] = {0x210954, 0x210958, 0x21095c, 0x210948};
  if (mode == 1) {
    for (std::uint32_t i = 0; i < 5; ++i) {
      const std::uint32_t e = m.g(0x160c20) + i * 0x18;
      if (m.r32(e + 0x14) == 0) continue;
      const std::uint32_t r = fb.call(0xa908e, {m.r32(e)});
      if (r != 0 && m.r32(r + 0xe8) == m.r32(e + 0x14)) {
        m.w32(r + 0xe8, 0);
        m.w32(r + 0xec, 0xffffffff);
      }
      drop(m.r32(e + 0x14));
      m.w32(e + 0x14, 0);
    }
    for (std::uint32_t a : kExtra) {
      if (m.r32(m.g(a)) == 0) continue;
      drop(m.r32(m.g(a)));
      m.w32(m.g(a), 0);
    }
    m.w32(m.g(0x160cb0), 0xffffffff);
  } else {
    for (std::uint32_t i = 0; i < 5; ++i) {
      const std::uint32_t h = m.r32(m.g(0x160c34) + i * 0x18);
      if (h != 0) fb.call(0x24090, {h});
    }
    if (m.r32(m.g(0x210954)) != 0) {
      fb.call(0x24090, {m.r32(m.g(0x210954))});
      fb.call(0x24090, {m.r32(m.g(0x210958))});
      fb.call(0x24090, {m.r32(m.g(0x21095c))});
    }
    if (m.r32(m.g(0x210948)) != 0) fb.call(0x24090, {m.r32(m.g(0x210948))});
    if (mode == 0) fb.call(0x1bdea, {m.g(0x18aa44)});
  }
  if (m.r32(m.g(0x21096c)) != 0) {
    fb.call(0x221b8, {m.r32(m.g(0x21096c))});
    m.w32(m.g(0x21096c), 0);
  }
}

std::uint32_t load_tactics_file(Mem& m, Fallback& fb, std::uint32_t name) {
  const std::uint32_t t = fb.call(0x276ec, {0x70, m.g(0xf9cd7), m.g(0xf9cc2), 0x233});
  if (t == 0) fatal(m, fb, 0xf9d08, 0xf9cde, 0xf9d21, 0xf9d0c, 0x234, 0xf9d45);
  m.w32(t + 0x14, 0);
  m.w8(t + 0x18, 0);
  m.w32(t + 0x54, 0);
  m.w32(t + 4, fb.call(0x2160c, {name, t}));
  if (m.r32(t + 4) == 0) {
    fb.call(0x27714, {t, m.g(0xf9d6f), 0x25e});
    fb.call(0x27eac, {m.g(0xf9d84), name});
    return 0;
  }
  str_copy(m, t + 0x5c, name);
  m.w32(t + 0xc, m.r32(t + 4));
  m.w32(t + 8, m.r32(t + 4) + m.r32(t));
  static const char kHead[] = "TACTICS";
  bool ok = true;
  for (std::uint32_t k = 0; k < 7 && ok; ++k) ok = m.r8(m.r32(t + 0xc) + k) == std::uint8_t(kHead[k]);
  if (!ok) {
    fb.call(0x27eac, {m.g(0xf9da5)});
    for (std::uint32_t i = 0; i < 0x80; ++i) {
      const std::uint32_t p = m.r32(t + 0xc);
      m.w32(t + 0xc, p + 1);
      fb.call(0x27eac, {m.g(0xf9dcb), m.r8(p)});
      if ((i & 0x1f) == 0) fb.call(0x27eac, {m.g(0xf9dcf)});
    }
    return 0;
  }
  m.w32(t + 0xc, m.r32(t + 0xc) + 0x6b);
  m.w8(t + 0x18, 0);
  for (std::uint32_t i = 0; i < 10; ++i) m.w32(t + 0x2c + 4 * i, 0);
  m.w32(m.g(0x210d98), list_push_front(m, fb, m.r32(m.g(0x210d98)), t));  // 0x2b4c5
  m.w32(t + 0x58, 1);
  m.w32(t + 0x1c, 0);
  m.w32(t + 0x6c, 0);
  m.w32(t + 0x10, 0);
  do {
    const std::uint32_t p = m.r32(t + 0xc);
    if (m.r32(p) == 3) {
      const std::uint32_t page = p + 0xc;
      fb.call(0x27eac, {m.g(0xf9dd1), page + 8});
      if (str_icmp(m, page + 8, m.g(0xf9ddb)) == 0) m.w32(t + 0x14, m.r32(t + 4) + m.r32(page));  // 0xb2e10
    }
    m.w32(t + 0xc, p + m.r32(p + 8) + 0xc);
  } while (m.r32(t + 0xc) < m.r32(t + 8));
  m.w32(t + 0xc, m.r32(t + 4) + 0x6b);
  return t;
}

std::uint8_t room_setup(Mem& m, Fallback& fb, std::uint32_t esp) {
  const std::uint32_t inner = esp - 0x10 - 4;
  m.w8(m.g(0x210d54), 0);
  release_bridge_sounds(m, fb, 1);  // 0x6231d
  mouse_track_on(m);                // 0x75682 (empty), 0x28274
  std::uint32_t P = m.r32(m.g(0x1896a4));
  if (P == 0 || m.r8(P + 0xa8) != 0xcf) fatal(m, fb, 0xfb206, 0xfb1e5, 0xfb21d, 0xfb20a, 0x240, 0xfb241);
  make_camera_records(m, fb);  // 0x8f250
  if (start_3d(m, fb) != 0) fatal(m, fb, 0xfb289, 0xfb262, 0xfb2a0, 0xfb28d, 0x24b, 0xfb2c4);  // 0xbcbdc
  screen_view(m, fb);                 // 0x9a6cf
  set_ambient(m, 0x3f0ccccd);         // 0xbd8f0
  load_screen_pictures(m, fb);        // 0x84cd6
  P = m.r32(m.g(0x1896a4));
  if (m.r32(P + 0xc) == 0) {
    fb.call(0x27eac, {m.g(0xfb329), m.g(0xfb2fe), m.g(0xfb2eb), 0x258});
    shut_down_3d(m, fb);  // 0xbccf8
    fatal(m, fb, 0xfb365, 0xfb346, 0xfb37c, 0xfb369, 0x25c, 0xfb3a0);
  }
  show_space_screen(m, fb, inner - 4);  // 0x84ec5
  make_stars(m, fb);                    // 0x85210
  P = m.r32(m.g(0x1896a4));
  m.w32(P + 0xa4, fb.call(0x276ec, {0x1c, m.g(0xfb3d2), m.g(0xfb3bf), 0x274}));
  if (m.r32(P + 0xa4) == 0) fatal(m, fb, 0xfb403, 0xfb3d9, 0xfb41a, 0xfb407, 0x277, 0xfb43e);
  const std::uint32_t fonts = m.r32(P + 0xa4);
  m.w32(fonts + 4, m.r32(m.g(0x210924)));
  m.w32(fonts + 8, m.r32(m.g(0x210930)));
  m.w32(fonts + 0xc, m.r32(m.g(0x21092c)));
  m.w32(fonts, fb.call(0x21f54, {m.g(0xfb468), 0, 0}));
  m.w32(fonts + 0x10, fb.call(0x21f54, {m.g(0xfb472), 0, 0}));
  m.w32(fonts + 0x14, fb.call(0x21f54, {m.g(0xfb47f), 0, 0}));
  m.w32(fonts + 0x18, fb.call(0x21f54, {m.g(0xfb48c), 0, 0}));
  m.w32(m.g(0x210df4), m.r32(m.g(0x210df4)) | 4);
  m.w32(m.g(0x210e08), 0);
  m.w32(m.g(0x210e18), 3);
  if (build_space_panels(m, fb, inner - 4) == 0) fatal(m, fb, 0xfb4ac, 0xfb499, 0xfb4c3, 0xfb4b0, 0x28d, 0xfb4e7);  // 0x83436
  play_sound(m, fb, m.g(0xfb4fa), 0, 8, 1, game_clock(m));  // 0x74bb4
  new_ship_lists(m, fb, inner - 4);  // 0x95595
  const std::uint32_t screen = m.r32(m.g(0x167f8c));
  if (screen != 0xffffffff && screen != 0x50) {
    m.w32(m.g(0x210dc0), 1);
    setup_encounter(m, fb, screen, inner - 8);  // 0x95753
  } else {
    m.w32(m.g(0x210dc0), 0);
    setup_encounter(m, fb, screen == 0x50 ? 0x50 : 8, inner - 8);
  }
  view_rectangle(m, 0.0f, 0.0f, 1.0f, 1.0f, 0.5f, 0.5f, 0xaab);  // 0xb9744
  add_render_flags(m, 0x4000);                                  // 0xbb480
  add_direction_light(m, 0, 0xbf800000, 1.0f);                   // 0xbd8fc
  make_scanner_buffer(m, fb);                                   // 0x85a80
  sensors_init(m);                                              // 0x894b4
  load_explosions(m, fb, inner - 4);                            // 0x7a941
  set_clip(m, fb, 0, 0, 0x27f, 0x1df);                          // 0x14840
  system_gauges(m, fb, true);                                   // 0x88919
  weapon_readouts(m, fb, 1);                                    // 0x86fac
  m.w32(m.g(0x210df4), m.r32(m.g(0x210df4)) | 4);
  m.w32(m.r32(m.g(0x1896a4)), 0);
  default_keys(m);              // 0x97f53
  load_options(m, fb, inner - 4);  // 0x9a387
  m.w8(m.g(0x210d58), 0);
  return 1;
}

std::uint8_t room_teardown(Mem& m, Fallback& fb, std::uint32_t esp) {
  const std::uint32_t ebp = esp - 0x10, event = ebp - 0x28;
  std::uint32_t P = m.r32(m.g(0x1896a4));
  fb.call(0x27714, {m.r32(m.r32(P + 0x84) + 0x10), m.g(0xfb195), 0x1ae});
  fb.call(0x279a4, {});
  mouse_track_off(m);  // 0x28294
  play_sound(m, fb, 0, 3, 8, 0, game_clock(m));  // 0x74bb4: everything stopped
  // 0x75693: empty
  if (m.r32(m.g(0x20fc54)) == 0) {
    const std::uint32_t L = m.r32(m.g(0x211380));
    for (std::uint32_t i = 0; i < m.r32(L); ++i) {
      const std::uint32_t s = m.r32(L + 0x10 + 4 * i);
      if (s == 0) continue;
      if ((m.r8(s + 0x28) & 0x80) == 0 && m.r32(s + 0x24) == 0) continue;
      if (m.r32(s + 0xcc) == 0) continue;
      m.w8(event, 6);
      m.w32(event + 4, m.r32(s + 0xcc));
      m.w32(event + 8, 0xffffffff);
      m.w32(event + 0xc, 0);
      m.w32(event + 0x10, 0xffffffff);
      m.w32(event + 0x14, 0xffffffff);
      kill_event(m, fb, event);  // 0x76fb9
    }
  }
  free_explosions(m, fb);  // 0x7a9d3
  while (m.r32(m.r32(m.g(0x211380))) > 0) remove_ship(m, fb, m.r32(m.r32(m.g(0x211380)) + 0x10));  // 0x945f9
  free_all_tactics(m, fb);       // 0x7ce40
  clear_target_displays(m);      // 0x91c78
  free_stars(m, fb);             // 0x8529c
  free_scanner_buffer(m, fb);    // 0x85b0f
  free_message_log(m, fb);       // 0x92b94
  free_presets(m, fb);           // 0x7a497
  P = m.r32(m.g(0x1896a4));
  const std::uint32_t fonts = m.r32(P + 0xa4);
  for (std::uint32_t f : {0x18u, 0x14u, 0x10u, 0u})
    if (m.r32(fonts + f) != 0) fb.call(0x221b8, {m.r32(fonts + f)});
  for (std::uint32_t f : {0x18u, 0x14u, 0x10u, 0u, 0xcu}) m.w32(fonts + f, 0);
  fb.call(0x279a4, {});
  fb.call(0x27714, {m.r32(P + 0xa4), m.g(0xfb1a8), 0x206});
  for (std::uint32_t i = 0; i < 6; ++i) fb.call(0x27714, {m.r32(P + 0x18 + 0x10 * i), m.g(0xfb1bb), 0x20f});
  free_screen_pictures(m, fb);  // 0x84e3d
  place_blips(m);               // 0x962ea
  free_ship_list(m, fb);        // 0x956e6
  free_camera_records(m, fb);   // 0x8f36d
  shut_down_3d(m, fb);          // 0xbccf8
  m.w32(m.g(0x210df4), m.r32(m.g(0x210df4)) & 0xf7);
  m.w32(m.g(0x210df4), m.r32(m.g(0x210df4)) & 0xfb);
  m.w32(m.g(0x210dc0), 0);
  m.w32(m.r32(m.g(0x1896a4)), 1);
  m.w32(m.g(0x166430), 0xffffffff);
  fb.call(0x27eac, {m.g(0xfb1ce)});
  return 1;
}

std::uint32_t combat_room(Mem& m, Fallback& fb, std::uint32_t esp) {
  const std::uint32_t ebp = esp - 0x10, inner = ebp - 0x18;
  bool hostile = false;
  room_setup(m, fb, inner - 4);  // 0x8166c
  std::uint32_t P = m.r32(m.g(0x1896a4));
  if (m.r32(m.g(0x18955c)) != m.r32(m.g(0x16642c))) {
    const std::uint32_t d = m.r32(m.g(0x18955c));
    if (d == 0) m.w8(P + 0x75, 1);
    else if (d == 1 || d == 2) m.w8(P + 0x75, 0);
    m.w32(m.g(0x16642c), d);
  }
  if (P != 0 && m.r32(P) == 0) delegate_slider(m, m.r32(P + 0x90));  // 0x6b8c6
  const std::uint32_t L0 = m.r32(m.g(0x211380));
  if (m.r8(P + 0x75) != 0 && L0 != 0 && m.r32(L0) > 1) {
    for (std::uint32_t i = 1; i < m.r32(L0); ++i)
      if ((m.r8(m.r32(L0 + 0x10 + 4 * i) + 0x2b) & 8) == 0) hostile = true;
    if (hostile) {
      battle_stations(m, fb);  // 0x7a560
      m.w8(m.g(0x210d60), 0);
      toggle_weapons_lock(m, fb, inner - 4);  // 0x794a0
      full_sliders(m);                        // 0x79164
      m.w32(m.r32(m.r32(P + 0x28) + 0xe3c) + 4, 0x64);
      m.w32(m.r32(m.r32(P + 0x28) + 0xe90) + 4, 0x64);
      if (m.r32(m.g(0x210d5c)) != 4) set_power_level(m, fb, inner - 8, 4);  // 0x7a2cc
    }
  }
  clear_target_slot(m);  // 0x8f5ed
  m.w32(m.g(0x210ae8), 7);
  m.w32(m.g(0x210df8), 0);
  if (m.r32(m.g(0x210dc0)) != 0) alert_on(m, fb);  // 0x785e7
  else alert_off(m, fb);                           // 0x7865d
  const std::uint32_t L = m.r32(m.g(0x211380));
  if (m.r32(L) > 1) choose_target(m, fb, m.r32(L) - 1);  // 0x95059
  ship_descriptions(m, fb, inner - 4);  // 0x932db
  place_camera(m, inner - 4);           // 0x8f86e
  request_camera(m, m.r32(L + 0xc), 0);  // 0x8f3d6
  P = m.r32(m.g(0x1896a4));
  if (P != 0 && m.r32(P) == 0) delegate_slider(m, m.r32(P + 0x90));
  weapons_lock(m, fb, m.r8(m.g(0x210d60)) != 0, inner - 8);  // 0x794f3
  raise_shields(m, fb, m.r8(m.g(0x210d61)) != 0);             // 0x79303
  choose_power_level(m, fb, std::int32_t(m.r32(m.g(0x210d5c))), inner - 8);  // 0x7a025
  acquire_target(m, fb, m.r32(L + 0xc));  // 0x78440
  if (m.r32(m.r32(L + 0xc) + 0x548) != 0) m.w32(L + 4, m.r32(m.r32(L + 0xc) + 0x548));
  space_battle(m, fb, inner - 4);  // 0x827c4
  const std::uint32_t f = m.r32(m.g(0x210df4));
  if ((f & 1) != 0 && (f & 2) == 0) fb.call(0x6aa01, {});
  if ((m.r32(m.g(0x210df4)) & 2) != 0 && m.r32(m.g(0x210ae8)) == 9) return m.r32(m.g(0x210ae8));
  room_teardown(m, fb, inner - 4);  // 0x8136a
  // 0x71e95: empty
  m.w32(m.g(0x167744), m.r32(m.g(0x210ae8)));
  return m.r32(m.g(0x210ae8));
}

void kill_event(Mem& m, Fallback& fb, std::uint32_t event) {
  const std::uint32_t o = m.r32(event + 4);
  const std::uint32_t ph = m.r32(o + 0x44);
  if (ph == 0 || m.r32(ph + 0x18) == 0 || (m.r8(o + 5) & 0x40) != 0) return;
  fb.call(0xa26ec, {event, m.r32(ph + 0x18)});  // RunEntries
  m.w8(o + 5, std::uint8_t(m.r8(o + 5) | 0x40));
  m.w8(o + 4, std::uint8_t(m.r8(o + 4) & 0xdf));
  script_effects(m, fb);  // 0x76ca6
}

}  // namespace afu::space
