// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/setup.h"

#include "afu/space/lists.h"
#include "afu/space/sound.h"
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

}  // namespace afu::space
