// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/widgets.h"
#include <initializer_list>

namespace afu::space {
namespace {

std::uint32_t table(Mem& m, std::uint32_t field) { return m.r32(m.r32(m.g(0x1896a4)) + field); }

// The next widget of the panel: kind, record, the rectangle from the record's rect_at, name, handler.
std::uint32_t add(Mem& m, std::uint32_t panel, std::uint32_t count, std::uint32_t kind, std::uint32_t rec,
                  std::uint32_t rect_at, std::uint32_t name, std::uint32_t handler) {
  const std::uint32_t w = m.r32(panel + 4) + m.r32(count) * 0x54;
  m.w32(w + 0x1c, kind);
  m.w32(w + 0x20, rec);
  for (std::uint32_t k = 0; k < 4; ++k) m.w32(w + 4 + 4 * k, m.r32(rec + rect_at + 4 * k));
  m.w32(w + 0x30, m.g(name));
  m.w32(w + 0x38, handler == 0 ? 0 : m.g(handler));
  return w;
}
void next(Mem& m, std::uint32_t count) { m.w32(count, m.r32(count) + 1); }

}  // namespace

void panel_init(Mem& m, std::uint32_t p) {
  m.w8(p, 1);
  for (std::uint32_t f : {4u, 8u, 0xcu, 0x10u, 0x1cu, 0x20u, 0x24u}) m.w32(p + f, 0);
  m.w8(p + 0x2c, 0);
  m.w8(p + 0x2d, 0);
  for (std::uint32_t f = 0x30; f <= 0x44; f += 4) m.w32(p + f, 0);
  m.w16(p + 0x50, 0);
  m.w32(p + 0x28, 0);
  m.w8(p + 0x48, 0);
  m.w32(p + 0x4c, 0);
}

void add_sliders(Mem& m, std::uint32_t panel, std::uint32_t first, std::uint32_t last, std::uint32_t count) {
  for (std::uint32_t i = first; i <= last; ++i) {
    const std::uint32_t r = table(m, 0x94) + (i << 6);
    m.w32(r + 0x3c, 0);
    const std::uint32_t w = add(m, panel, count, 8, r, 0x18, 0xf284e, 0);
    m.w8(w + 0x48, 1);
    m.w32(w + 0x4c, m.g(0x314cc));
    next(m, count);
  }
}

void add_labels(Mem& m, std::uint32_t panel, std::uint32_t first, std::uint32_t last, std::uint32_t count) {
  for (std::uint32_t i = first; i <= last; ++i) {
    const std::uint32_t r = table(m, 0x7c) + (i << 6);
    m.w8(r, 0);
    const std::uint32_t w = m.r32(panel + 4) + m.r32(count) * 0x54;
    m.w32(w + 0x1c, 5);
    m.w32(w + 0x20, r);
    m.w32(w + 0x24, m.r32(table(m, 0xa4) + 0xc));
    add(m, panel, count, 5, r, 0x28, 0xf286e, 0);
    next(m, count);
  }
}

void add_hotspots(Mem& m, std::uint32_t panel, std::uint32_t first, std::uint32_t last, std::uint32_t count) {
  for (std::uint32_t i = first; i <= last; ++i) {
    const std::uint32_t r = table(m, 0x9c) + i * 0x1c;
    m.w8(r, 0);
    m.w32(r + 0x18, 0);
    add(m, panel, count, 0xa, r, 4, 0xf2885, 0x289de);
    next(m, count);
  }
}

namespace {
void button(Mem& m, std::uint32_t panel, std::uint32_t r, std::uint32_t count, std::uint32_t name) {
  m.w8(r + 1, 0);
  m.w32(r + 4, 0);
  const std::uint32_t w = m.r32(panel + 4) + m.r32(count) * 0x54;
  m.w32(w + 0x1c, 1);
  m.w32(w + 0x20, r);
  m.w32(w + 0x24, m.r32(table(m, 0xa4) + 4));
  add(m, panel, count, 1, r, 0x20, name, 0x28d24);
  next(m, count);
}
}  // namespace

void add_buttons(Mem& m, std::uint32_t panel, std::uint32_t first, std::uint32_t last, std::uint32_t count) {
  for (std::uint32_t i = first; i <= last; ++i) button(m, panel, table(m, 0x8c) + (i << 6), count, 0xf2894);
}
void add_button(Mem& m, std::uint32_t panel, std::uint32_t i, std::uint32_t count) {
  button(m, panel, table(m, 0x8c) + (i << 6), count, 0xf2914);
}

void add_toggles(Mem& m, std::uint32_t panel, std::uint32_t first, std::uint32_t last, std::uint32_t count) {
  for (std::uint32_t i = first; i <= last; ++i) {
    const std::uint32_t r = table(m, 0xa0) + i * 0x58;
    m.w8(r + 1, 0);
    for (std::uint32_t f : {4u, 0x40u, 0x44u, 0x48u, 0x4cu}) m.w32(r + f, 0);
    const std::uint32_t w = m.r32(panel + 4) + m.r32(count) * 0x54;
    m.w32(w + 0x1c, 0xb);
    m.w32(w + 0x20, r);
    m.w32(w + 0x24, m.r32(table(m, 0xa4) + 4));
    add(m, panel, count, 0xb, r, 0x20, 0xf28a2, 0x2900e);
    next(m, count);
  }
}

void add_areas(Mem& m, std::uint32_t panel, std::uint32_t first, std::uint32_t last, std::uint32_t count) {
  for (std::uint32_t i = first; i <= last; ++i) {
    add(m, panel, count, 2, table(m, 0x84) + i * 0x14, 0, 0xf28b3, 0);
    next(m, count);
  }
}
void add_area(Mem& m, std::uint32_t panel, std::uint32_t i, std::uint32_t count) {
  add(m, panel, count, 2, table(m, 0x84) + i * 0x14, 0, 0xf28bf, 0);
  next(m, count);
}
void add_drop_areas(Mem& m, std::uint32_t panel, std::uint32_t first, std::uint32_t last, std::uint32_t count) {
  for (std::uint32_t i = first; i <= last; ++i) {
    add(m, panel, count, 0xc, table(m, 0x84) + i * 0x14, 0, 0xf28cb, 0);
    next(m, count);
  }
}

void add_lists(Mem& m, std::uint32_t panel, std::uint32_t first, std::uint32_t last, std::uint32_t count) {
  for (std::uint32_t i = first; i <= last; ++i) {
    const std::uint32_t r = table(m, 0x88) + i * 0x30;
    m.w32(r, 0);
    m.w32(r + 4, 0);
    m.w32(r + 8, 0xffffffff);
    m.w32(r + 0xc, 0xffffffff);
    m.w32(r + 0x24, 0);
    m.w32(r + 0x2c, 0);
    const std::uint32_t w = m.r32(panel + 4) + m.r32(count) * 0x54;
    m.w32(w + 0x1c, 4);
    m.w32(w + 0x20, r);
    m.w32(w + 4, m.r32(r + 0x10));
    m.w32(w + 8, m.r32(r + 0x14));
    m.w32(w + 0xc, m.r32(r + 0x10) + 0x77);
    m.w32(w + 0x10, m.r32(r + 0x14) + 0x11);
    m.w32(w + 0x30, m.g(0xf28e3));
    m.w32(w + 0x38, m.g((m.r8(r + 0x18) & 0x40) != 0 ? 0x28aef : 0x28a66));
    next(m, count);
  }
}

void add_picture(Mem& m, std::uint32_t panel, std::uint32_t i, std::uint32_t count) {
  const std::uint32_t r = table(m, 0x90) + i * 0x68;
  m.w8(r, 0);
  m.w32(r + 4, 0);
  add(m, panel, count, 7, r, 0x30, 0xf28f0, 0x293d0);
  next(m, count);
}

void add_frame(Mem& m, std::uint32_t panel, std::uint32_t i, std::uint32_t count) {
  add(m, panel, count, 6, table(m, 0x78) + i * 0x1c, 0, 0xf2909, 0);
  next(m, count);
}

void add_meter(Mem& m, std::uint32_t panel, std::uint32_t i, std::uint32_t count) {
  add(m, panel, count, 9, table(m, 0x98) + i * 0x68, 0x18, 0xf2933, 0);
  next(m, count);
}

void ring_widgets(Mem& m, std::uint32_t panel, std::uint32_t first, std::uint32_t last) {
  const std::uint32_t base = m.r32(panel + 4);
  for (std::uint32_t i = first; i <= last - 1; ++i) m.w32(base + i * 0x54 + 0x44, base + (i + 1) * 0x54);
  m.w32(base + last * 0x54 + 0x44, base + first * 0x54);
}

}  // namespace afu::space
