// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/ui.h"
#include "afu/space/menu.h"
#include "afu/space/tactics.h"

#include "afu/space/gfx.h"
#include "afu/space/stars.h"

namespace afu::space {

namespace {

inline std::int32_t I(Mem& m, std::uint32_t a) { return std::int32_t(m.r32(a)); }
inline std::int32_t clk(Mem& m) { return I(m, m.g(0x159554)); }  // one read of the game clock

// The due time pulled back to now when it is more than 0x110d away (three or four clock reads).
void pull_back(Mem& m, std::uint32_t due) {
  std::int32_t d = I(m, due) - clk(m);
  if (d <= 0)
    d = -(I(m, due) - clk(m));
  else
    d = I(m, due) - clk(m);
  if (d > 0x110d) m.w32(due, std::uint32_t(clk(m)));
}

void mark(Mem& m, std::uint32_t b, std::int32_t dy) {
  mark_dirty_rows(m, I(m, b + 8), I(m, b + 0xc) + dy, I(m, b + 0x10), I(m, b + 0x14));
}

void caption(Mem& m, std::uint32_t b) {
  if (m.r32(b + 0x4c) == 0) return;
  gfx_set_target(m, 2);
  gfx_text(m, m.r32(b + 0x50) + (m.r32(b + 0x48) != 0 ? 0xf : 0), m.r32(b + 0x54), m.r32(b + 0x4c), m.r32(b + 0x10) - 2);
}

}  // namespace

bool button_ready(Mem& m, std::uint32_t b) {
  if (m.r8(b + 1) == 0) return false;
  if (m.r8(b) != 0) return false;
  pull_back(m, b + 4);
  if (clk(m) < I(m, b + 4)) return false;
  clear_rows(m, I(m, b + 8), I(m, b + 0xc), I(m, b + 0x10), I(m, b + 0x14), 0);  // 0x28ca2
  put_picture(m, I(m, b + 8), I(m, b + 0xc), m.r32(b + 0x38));
  mark(m, b, 0);
  m.w32(b + 4, std::uint32_t(clk(m) + 0x48));
  m.w8(b + 1, 0);
  return true;
}

bool slider_ready(Mem& m, std::uint32_t s) {
  pull_back(m, s + 4);
  if (m.r8(s) == 0) return false;
  if (clk(m) < I(m, s + 4)) return false;
  slider_release(m, s);  // 0x2935b
  return true;
}

void slider_release(Mem& m, std::uint32_t s) {
  put_picture(m, I(m, s + 8), I(m, s + 0xc), m.r32(s + 0x48));
  put_picture(m, I(m, s + 0x18), I(m, s + 0x1c), m.r32(s + 0x60));
  mark(m, s, 0);
  m.w32(s + 4, 0);
  m.w8(s, 0);
}

void button_blink(Mem& m, std::uint32_t b) {
  if (m.r8(b) == 0) {
    put_picture(m, I(m, b + 8), I(m, b + 0xc), m.r32(b + 0x3c));
    mark(m, b, -1);
    m.w8(b + 1, 1);
  } else if (I(m, b + 4) < clk(m)) {
    const bool lit = m.r8(b + 1) != 0;
    put_picture(m, I(m, b + 8), I(m, b + 0xc), m.r32(b + (lit ? 0x38 : 0x3c)));
    mark(m, b, -1);
    m.w8(b + 1, lit ? 0 : 1);
  }
  m.w32(b + 4, std::uint32_t(clk(m) + 0x91));
}

void box_timer(Mem& m, std::uint32_t b) {
  pull_back(m, b + 0x18);
  if (I(m, b + 0x18) > clk(m)) return;
  m.w8(b, 0);
  m.w32(b + 0x18, std::uint32_t(clk(m) + 0x24));
  draw_cleared_box(m, b);
}

void toggle_button(Mem& m, Fallback& fallback, std::uint32_t b) {
  pull_back(m, b + 4);
  if (m.r32(b + 0x48) == 0) {
    if (I(m, b + 4) >= clk(m)) return;
    const std::uint32_t sw = m.r32(b + 0x40);
    if (m.r32(sw + 4) != 0)
      menu_close_group(m, fallback, sw);  // 0x96ea7
    else
      menu_open_group(m, fallback, sw);  // 0x96e6e
    put_picture(m, I(m, b + 8), I(m, b + 0xc), m.r32(b + 0x38));
    caption(m, b);
    m.w32(b + 4, std::uint32_t(clk(m) + 0x48));
    m.w8(b + 1, 0);
    mark(m, b, 0);
    m.w32(m.g(0x1680f0), 0xffffffffu);
    return;
  }
  if (m.r8(b) == 0) {
    put_picture(m, I(m, b + 8), I(m, b + 0xc), m.r32(b + 0x3c));
    mark(m, b, 0);
    m.w8(b + 1, 1);
  } else if (I(m, b + 4) < clk(m)) {
    if (m.r8(b + 1) != 0) {
      put_picture(m, I(m, b + 8), I(m, b + 0xc), m.r32(b + 0x38));
      mark(m, b, 0);
      m.w8(b + 1, 0);
      engage(m, fallback, 0);
    } else {
      put_picture(m, I(m, b + 8), I(m, b + 0xc), m.r32(b + 0x3c));
      mark(m, b, 0);
      m.w8(b + 1, 1);
    }
  }
  caption(m, b);
  m.w32(b + 4, std::uint32_t(clk(m) + 0x48));
  m.w32(m.g(0x1680f0), m.r32(b + 0x44));
}

void refresh_group(Mem& m, Fallback& fallback, std::uint32_t first) {
  for (std::uint32_t n = m.r32(first + 0x44); n != first; n = m.r32(n + 0x44)) {
    if (m.r32(n + 0x24) != 0 && std::uint8_t(fallback.call(0x225b8, {m.r32(n + 0x24)})) == 0)
      fallback.call(0x22350, {m.r32(n + 0x24), m.r32(m.g(0x102ac4))});
    const std::uint32_t kind = m.r32(n + 0x1c), r = m.r32(n + 0x20);
    if (kind == 1) {
      if (m.r8(r + 1) != 0) {
        m.w32(r + 4, 0);
        button_blink(m, r);
      }
    } else if (kind == 10) {
      if (m.r8(r) != 0) {
        m.w32(r + 0x18, 0);
        box_timer(m, r);
      }
    } else if (kind == 11) {
      if (m.r8(r + 1) != 0) {
        m.w32(r + 4, 0);
        toggle_button(m, fallback, r);
      }
    } else {
      fallback.call(0x27eac, {m.g(0xf296a), m.g(0xf2955), m.g(0xf2941), 0x45e});  // "ERROR: %s\nFILE: %s\nLINE: %d\n"
      fallback.call(0x27eac, {m.g(0xf2987), kind});                             // "ITEM ID %d\n"
      return;
    }
  }
}

std::uint32_t read_key_event(Mem& m, Fallback& fallback) {
  const std::uint32_t k = fallback.call(0x28500, {});
  const std::uint32_t r = m.g(0x20fb7c);
  if (k == 0) {
    m.w32(r + 4, 0);
    m.w32(r + 8, 0);
    m.w32(r, 0);
    m.w32(r + 0xc, 0);
  } else if ((k & 0xffff0000u) == 0xfedc0000u) {
    m.w32(r + 4, 0);
    m.w32(r + 8, 0);
    m.w32(r, k & 0xffff);
    m.w32(r + 0xc, m.r32(m.g(0x20fb6c)));
  } else {
    m.w32(r + 4, k & 0xff);
    m.w32(r + 8, std::uint32_t(std::int32_t(k) >> 16) & 0xff00);
    m.w32(r, std::uint32_t(std::int32_t(k) >> 16) & 0xff);
    m.w32(r + 0xc, 0);
  }
  return r;
}

std::uint32_t next_key(Mem& m, std::uint32_t e) {
  const std::uint32_t out = m.g(0x1032bc);
  if (m.r32(e + 0xc) == 0) {
    if (m.r32(e + 8) == 0) {
      m.w32(out, 0);
    } else {
      m.w32(out, m.r32(e + 8));
      m.w32(e + 8, 0);
    }
  } else {
    const std::uint32_t p = m.r32(e + 0xc);
    m.w32(e + 0xc, p + 1);
    const std::int8_t c = std::int8_t(m.r8(p));
    if (c == -1) {
      m.w32(out, m.r32(e) == 0 ? 0 : (m.r32(e) & 0xff00));
      m.w32(e + 0xc, 0);
    } else {
      m.w32(out, m.r32(m.g(0x1031a4) + std::uint32_t(std::int32_t(c)) * 4));
    }
  }
  return m.r32(out);
}

}  // namespace afu::space
