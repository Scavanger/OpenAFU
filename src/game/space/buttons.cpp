// SPDX-License-Identifier: GPL-3.0-or-later
// The space screen's button and gauge handlers (called through the widget records' +0x38 .. +0x4c).
#include "afu/space/buttons.h"

#include "afu/space/menu.h"
#include "afu/space/tactics.h"

namespace afu::space {
namespace {

std::uint32_t P(Mem& m) { return m.r32(m.g(0x1896a4)); }
std::uint32_t clock(Mem& m) { return m.r32(m.g(0x159554)); }
std::int32_t si(std::uint32_t v) { return std::int32_t(v); }
// the record of button `i` of the panel list at P + `list`
std::uint32_t button(Mem& m, std::uint32_t list, std::uint32_t i) { return m.r32(m.r32(P(m) + list) + i * 0x54 + 0x20); }
std::uint32_t player(Mem& m) { return m.r32(m.r32(m.g(0x211380)) + 0xc); }

// 0x289de: a blinking light: its time (+0x18) kept within 0x110d of the clock; when due, lit
// (+0) for 0x24 and drawn (0x32073).
void blink_light(Mem& m, Fallback& fb, std::uint32_t r) {
  std::int32_t d = si(m.r32(r + 0x18)) - si(clock(m));
  if (d <= 0) d = -d;
  if (d > 0x110d) m.w32(r + 0x18, clock(m));
  if (si(m.r32(r + 0x18)) <= si(clock(m))) {
    m.w8(r, 1);
    m.w32(r + 0x18, clock(m) + 0x24);
    fb.call(0x32073, {r});
  }
}

// 0x28a66 / 0x28aef: a gauge dragged with the mouse (x 0x158384): the level (+4) from where the
// mouse is over the gauge (+0x10 its left), 0..100 over 0x71 pixels, or 0..1 over 3; drawn (0x3228c).
void drag_gauge(Mem& m, Fallback& fb, std::uint32_t r, std::uint32_t width_add, std::uint32_t lo_level,
                std::uint32_t hi_level, std::uint32_t div, std::uint32_t mul, bool by_less) {
  std::int32_t x = si(m.r32(m.g(0x158384)));
  const std::int32_t left = si(m.r32(r + 0x10));
  if (x <= left) {
    m.w32(r + 4, lo_level);
  } else if (by_less ? left + std::int32_t(width_add) <= x : !(left + std::int32_t(width_add) < x)) {
    m.w32(r + 4, hi_level);
  } else {
    x -= left;
    // fildl, fdivl, fmull, fstps (a float), then fistpl with truncation (0xb6dca)
    const float f = float(double(x) / m.rd(m.g(div)) * m.rd(m.g(mul)));
    m.w32(r + 4, std::uint32_t(std::int32_t(f)));
  }
  fb.call(0x3228c, {r});
}

// 0x293d0: a slider's knob drawn (+8 / +0xc place, +0x4c picture; +0x18 - 1 / +0x1c + 1 its
// shadow, +0x64), the rows marked, lit (+0) for 0x24 (+4).
void slider_knob(Mem& m, Fallback& fb, std::uint32_t r) {
  fb.call(0x36113, {m.r32(r + 8), m.r32(r + 0xc), m.r32(r + 0x4c)});
  fb.call(0x36113, {m.r32(r + 0x18) - 1, m.r32(r + 0x1c) + 1, m.r32(r + 0x64)});
  fb.call(0x345ba, {m.r32(r + 8), m.r32(r + 0xc), m.r32(r + 0x10), m.r32(r + 0x14)});
  m.w32(r + 4, clock(m) + 0x24);
  m.w8(r, 1);
}

// 0x791b3: SELF DESTRUCT: armed (0x210d8c = clock + 0x16bc; the countdown voice 0x55) or, armed,
// called off (0x56); the button blinks (0x28d24).
void self_destruct(Mem& m, Fallback& fb, std::uint32_t r) {
  m.w32(r + 4, 0);
  if (m.r32(m.g(0x210d8c)) != 0) {
    m.w32(m.g(0x210d8c), 0);
    m.w8(r + 1, 1);
    m.w8(m.g(0x210e04), 1);
    fb.call(0x751e0, {0x56});
    fb.call(0x7515c, {0x56, 0x246, 1});
  } else {
    m.w32(m.g(0x210d8c), clock(m) + 0x16bc);
    m.w8(r + 1, 0);
    fb.call(0x751e0, {0x56});
    fb.call(0x7515c, {0x55, 0x246, 1});
  }
  fb.call(0x28d24, {r});
}

// 0x79251: buttons 0x1f..0x24 of the list at P + 0x18 unlit (+4 = 0); the screen redrawn.
void unlight_view_buttons(Mem& m) {
  for (std::uint32_t i = 0x1f; i <= 0x24; ++i) m.w32(button(m, 0x18, i) + 4, 0);
  m.w8(m.g(0x210e04), 1);
}

// 0x792a0: RAISE / LOWER SHIELDS (0x210d61 toggled; raising sounds 0x18), then 0x79303.
void toggle_shields(Mem& m, Fallback& fb) {
  m.w8(m.g(0x210d61), m.r8(m.g(0x210d61)) == 1 ? 0 : 1);
  if (m.r8(m.g(0x210d61)) != 0) fb.call(0x75090, {0x18, 0});
  fb.call(0x79303, {m.r8(m.g(0x210d61))});
}

// 0x7970f: PHASERS and TORPEDOES together: the handlers (+0x38, +0x40) of the view's buttons at
// +0x540 and +0x594 of its list, each with its record.
void both_weapons(Mem& m, Fallback& fb) {
  const std::uint32_t list = m.r32(P(m) + m.r32(m.g(0x210e18)) * 0x10 + 0x18);
  for (const std::uint32_t b : {list + 0x540, list + 0x594}) {
    if (m.r32(b + 0x38) != 0) fb.call(m.r32(b + 0x38) - m.shift, {m.r32(b + 0x20)});
    if (m.r32(b + 0x40) != 0) fb.call(m.r32(b + 0x40) - m.shift, {m.r32(b + 0x20)});
  }
}

// 0x797b8: a speed button (0x21..0x2a of the list at P + 0x28): the speed 0x210e94 = 0x2e·5·n, its
// readout written ("%d", box +0x10 at P+0x28's +0x9f8 record) and drawn; full stop and full speed
// say so (0x24, 0x23).
void speed_button(Mem& m, Fallback& fb, std::uint32_t r, std::uint32_t esp) {
  if (m.r8(r + 1) == 0) {
    m.w32(r + 4, 0);
    m.w8(r + 1, 0);
    fb.call(0x28d24, {r});
  }
  std::uint32_t speed = m.stale32(esp - 0x10 - 4);  // local -4 (set when the button is found)
  for (std::uint32_t i = 0x21; i <= 0x2a; ++i)
    if (button(m, 0x28, i) == r) {
      speed = (i - 0x21) * 5;
      break;
    }
  const std::uint32_t box = m.r32(m.r32(P(m) + 0x28) + 0x9f8);
  fb.call(0x14a94, {m.r32(box), m.r32(box + 4), m.r32(box + 8), m.r32(box + 0xc), 0});
  fb.call(0xb0b03, {m.r32(box + 0x10), m.g(0xf94d3), speed});
  m.w32(m.g(0x210e94), speed * 0x2e);
  fb.call(0x318a5, {box});
  if (speed == 0) fb.call(0x75090, {0x24, 0});
  if (speed == 0x2d) fb.call(0x75090, {0x23, 0});
}

// 0x798b1: the next target (0x8f924), the screen redrawn.
void next_target(Mem& m, Fallback& fb) {
  fb.call(0x8f924, {});
  m.w8(m.g(0x210e04), 1);
}

// The tactics menu's seven buttons (0x1e..0x24 of the list at P + 0x58).
std::uint32_t menu_button(Mem& m, std::uint32_t i) { return button(m, 0x58, i + 0x1e); }

// 0x799fe / 0x79a9b: the menu scrolled up / down a row (0x2113d4), or else the cursor (0x1680f0)
// moved; the cursor's button lit; the buttons set (0x97260).
void menu_up(Mem& m, Fallback& fb) {
  if (si(m.r32(m.g(0x2113d4))) > 0) m.w32(m.g(0x2113d4), m.r32(m.g(0x2113d4)) - 1);
  else if (si(m.r32(m.g(0x1680f0))) > 0) m.w32(m.g(0x1680f0), m.r32(m.g(0x1680f0)) - 1);
  else m.w32(m.g(0x1680f0), 0);
  for (std::uint32_t i = 0; i < 7; ++i) m.w8(menu_button(m, i) + 1, 0);
  m.w8(menu_button(m, m.r32(m.g(0x1680f0))) + 1, 1);
  menu_set_buttons(m, fb);
}
void menu_down(Mem& m, Fallback& fb) {
  std::int32_t rows = 0;  // 0x2b6da: the list's length
  for (std::uint32_t n = m.r32(m.g(0x2113d0)); n != 0; n = m.r32(n + 8)) ++rows;
  if (si(m.r32(m.g(0x2113d4))) + 7 < rows) m.w32(m.g(0x2113d4), m.r32(m.g(0x2113d4)) + 1);
  else if (si(m.r32(m.g(0x1680f0))) < 6) m.w32(m.g(0x1680f0), m.r32(m.g(0x1680f0)) + 1);
  else if (si(m.r32(m.g(0x1680f0))) == -1) m.w32(m.g(0x1680f0), 6);
  for (std::uint32_t i = 0; i < 7; ++i) m.w8(menu_button(m, i) + 1, 0);
  m.w8(menu_button(m, m.r32(m.g(0x1680f0))) + 1, 1);
  menu_set_buttons(m, fb);
}

// 0x79b53: a menu row clicked: it becomes the cursor (lit, the others unlit, each redrawn 0x31649);
// the ship back to manual (0x97545(0)).
void menu_row(Mem& m, Fallback& fb, std::uint32_t r) {
  std::int32_t row = -1;
  for (std::uint32_t i = 0; i < 7; ++i) {
    const std::uint32_t b = menu_button(m, i);
    if (r == b) {
      row = std::int32_t(i);
      m.w8(b + 1, 1);
      fb.call(0x31649, {b});
    } else if (m.r8(b + 1) != 0) {
      m.w8(b + 1, 0);
      fb.call(0x31649, {b});
    }
  }
  if (row != -1) {
    fb.call(0x97545, {0});
    m.w32(m.g(0x1680f0), std::uint32_t(row));
  }
}

// 0x798ce: ENGAGE: with a row under the cursor that is lit: a group opens or closes (0x96e6e /
// 0x96ea7), an entry starts the player's tactics there (0x97545(1), 0x7e500, +0x554 set); else
// the ship goes manual (with 0xf: not lit). Sound 0xe when lit.
void engage_button(Mem& m, Fallback& fb, std::uint32_t r) {
  if (m.r32(m.g(0x1680f0)) == 0xffffffff) {
    fb.call(0x97545, {0});
    return;
  }
  if (m.r8(r + 1) == 0) {
    fb.call(0x97545, {0});
    fb.call(0x75090, {0xf, 0});
    return;
  }
  fb.call(0x75090, {0xe, 0});
  const std::uint32_t b = menu_button(m, m.r32(m.g(0x1680f0)));
  const std::uint32_t item = m.r32(b + 0x40);
  if (item == 0) {
    fb.call(0x97545, {0});
    return;
  }
  const std::uint32_t kind = m.r32(item);
  if (kind == 2) {
    fb.call(m.r32(item + 4) != 0 ? 0x96ea7 : 0x96e6e, {item});
  } else if (kind == 1) {
    fb.call(0x27eac, {m.g(0xf94d8), m.r32(b + 0x4c)});
    fb.call(0x97545, {1});
    start_tactic(m, fb, m.r32(player(m) + 0x550), m.r32(item + 8));  // 0x7e500
    m.w8(player(m) + 0x554, 1);
  }
}

// 0x79fb9: the power preset whose box (0x23..0x27 of the list at P + 0x48) is ticked, chosen again
// (0x7a025).
void power_preset(Mem& m, Fallback& fb) {
  std::int32_t level = -1;
  for (std::uint32_t i = 0; i < 5; ++i)
    if (m.r8(button(m, 0x48, i + 0x23)) != 0) {
      level = std::int32_t(i);
      break;
    }
  if (level != -1) fb.call(0x7a025, {std::uint32_t(level)});
}

// 0x769ad(ship, n): the n-th of the ship's hail answers (its script object +0xcc, list +0xd8; once,
// bit n of the record +0xc0 +8): the condition (0xa5939) and results (0xa27a7) run with an event
// record (event 6, the script object) at frame - 0x3c, then 0x76ca6. Returns whether the
// conversation ran.
bool hail_answer(Mem& m, Fallback& fb, std::uint32_t ship, std::uint32_t n, std::uint32_t esp) {
  const std::uint32_t object = m.r32(ship + 0xcc);
  const std::uint32_t rec = m.r32(ship + 0x564) + 0xc0;
  const std::uint32_t bit = 1u << (n & 31);
  if (m.r32(rec + 8) & bit) return false;
  m.w32(rec + 8, m.r32(rec + 8) | bit);
  bool talked = false;
  std::uint32_t status = 0;
  std::uint32_t count = 0;
  const std::uint32_t ev = esp - 0x10 - 0x3c;  // the event record (locals -0x3c .. -0x28)
  for (std::uint32_t node = m.r32(object + 0xd8); node != 0; node = m.r32(node + 8)) {
    if (m.r32(node) == 0) continue;
    if (++count != n) continue;
    m.w8(ev, 6);
    m.w32(ev + 4, m.r32(ship + 0xcc));
    m.w32(ev + 8, 0xffffffff);
    m.w32(ev + 0xc, 0);
    m.w32(ev + 0x10, 0xffffffff);
    m.w32(ev + 0x14, 0xffffffff);
    const std::uint32_t entry = m.r32(node);
    if (m.r32(entry) != 0) {
      status |= fb.call(0xa5939, {ev, m.r32(entry)});
      if ((status & 0xffff5fff) == 0) fb.call(0xa27a7, {ev, m.r32(entry + 4)});
    } else {
      fb.call(0xa27a7, {ev, m.r32(entry + 4)});
    }
    talked = std::uint8_t(fb.call(0x76ca6, {})) != 0;
  }
  return talked;
}

// 0x79e7c: HAIL: with no target (or one destroyed, or not answering: +0x28 bit 7) the "no answer"
// voice 0x5b; a pending script request 7 / 8 / 14 is run (0x211584 = 7, 0x76ca6); else the
// target's hail answer for how the fight stands (0x768b7, 0x769ad); no conversation: 0x5b.
void hail(Mem& m, Fallback& fb, std::uint32_t esp) {
  const std::uint32_t list = m.r32(m.g(0x211380));
  const std::uint32_t target = m.r32(list + 4);
  bool talked = false;
  if (target == 0 || m.r32(target + 0x24) != 0 || (m.r8(target + 0x28) & 0x80) != 0) {
    fb.call(0x75090, {0x5b, 0});
    return;
  }
  const std::int32_t request = std::int32_t(m.r32(m.g(0x211581))) >> 24;
  if (request != -1) {
    if (request == 7 || request == 8 || request == 0xe) {
      m.w8(m.g(0x211584), 7);
      fb.call(0x27eac, {m.g(0xf94ee)});
      talked = std::uint8_t(fb.call(0x76ca6, {})) != 0;
    }
  } else if (m.r32(target + 0xcc) != 0 && m.r32(m.r32(target + 0xcc) + 0xd8) != 0) {
    fb.call(0x27eac, {m.g(0xf9511)});
    const std::uint32_t standing = fb.call(0x768b7, {target});
    talked = hail_answer(m, fb, target, standing, esp - 0x10 - 0xc - 8 - 4);
  }
  if (!talked) fb.call(0x75090, {0x5b, 0});
}

}  // namespace

bool space_button(Mem& m, Fallback& fb, std::uint32_t fn, std::uint32_t arg, std::uint32_t esp) {
  switch (fn) {
    case 0x289de: blink_light(m, fb, arg); return true;
    case 0x28a66: drag_gauge(m, fb, arg, 0x71, 0, 0x64, 0xf2810, 0xf2818, true); return true;
    case 0x28aef: drag_gauge(m, fb, arg, 3, 0, 1, 0xf2820, 0xf2828, false); return true;
    case 0x293d0: slider_knob(m, fb, arg); return true;
    case 0x791b3: self_destruct(m, fb, arg); return true;
    case 0x79251: unlight_view_buttons(m); return true;
    case 0x792a0: toggle_shields(m, fb); return true;
    case 0x796c8: fb.call(0x8743d, {player(m)}); return true;           // PHASERS
    case 0x796e9: fb.call(0x85e1a, {player(m), 0, 0}); return true;     // TORPEDOES
    case 0x7970f: both_weapons(m, fb); return true;
    case 0x797b8: speed_button(m, fb, arg, esp); return true;
    case 0x798b1: next_target(m, fb); return true;
    case 0x798ce: engage_button(m, fb, arg); return true;
    case 0x799fe: menu_up(m, fb); return true;
    case 0x79a9b: menu_down(m, fb); return true;
    case 0x79b53: menu_row(m, fb, arg); return true;
    case 0x79e7c: hail(m, fb, esp); return true;
    case 0x79fb9: power_preset(m, fb); return true;
    case 0x769ad: return true;  // (only through the ports above)
    default: return false;
  }
}

}  // namespace afu::space
