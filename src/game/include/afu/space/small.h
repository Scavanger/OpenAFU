// SPDX-License-Identifier: GPL-3.0-or-later
// Small routines the tactical screen uses from elsewhere in the game (each one or two lines in the
// original).
#pragma once
#include <cstdint>

#include "afu/space/mem.h"

namespace afu::space {

// 0x13b74: the sound effects' volume ([0x102ac4]).
inline std::uint32_t effects_volume(Mem& m) { return m.r32(m.g(0x102ac4)); }
// 0x288ff: a panel button's value (+0xc).
inline std::uint32_t button_value(Mem& m, std::uint32_t button) { return m.r32(button + 0xc); }
// 0x2891e: `count` mode buttons (0x40 bytes each) unlit.
inline void unlight_buttons(Mem& m, std::uint32_t first, std::uint32_t count) {
  for (std::uint32_t i = 0; i < count; ++i) m.w8(first + i * 0x40, 0);
}
// 0x92c7f: a ship class marked in [0x21137c] (bit `cls & 31`).
inline void mark_class(Mem& m, std::uint8_t cls) { m.w32(m.g(0x21137c), m.r32(m.g(0x21137c)) | (1u << (cls & 0x1f))); }
// 0x9518c: whether more than one model of a kind is loaded ([0x21138c] + 4 × kind); the original
// returns it in AL with the bits of kind × 4 above.
inline std::uint32_t kind_shared(Mem& m, std::uint32_t kind) {
  return ((kind * 4) & 0xffffff00u) | (std::int32_t(m.r32(m.g(0x21138c) + 4 * kind)) > 1 ? 1u : 0u);
}
// 0x79164: the phaser and torpedo charge buttons (0x1f..0x24 of the weapons panel) full (100), the
// panel to be redrawn.
inline void weapon_buttons_full(Mem& m) {
  const std::uint32_t list = m.r32(m.r32(m.g(0x1896a4)) + 0x18);
  for (std::uint32_t i = 0x1f; i < 0x25; ++i) m.w32(m.r32(list + i * 0x54 + 0x20) + 4, 100);
  m.w8(m.g(0x210e04), 1);
}
// 0x96c73: every vertex of an object's model (+0x18 → +8: submeshes of 0x2c, each count at +0 and
// vertices at +0xc) scaled by `scale`.
inline void scale_model(Mem& m, std::uint32_t object, float scale) {
  const std::uint32_t model = m.r32(m.r32(object + 0x18) + 8);
  for (std::int32_t s = 0; s < std::int32_t(m.r32(model + 4)); ++s) {
    const std::uint32_t sm = m.r32(model + 8) + std::uint32_t(s) * 0x2c;
    for (std::int32_t v = 0; v < std::int32_t(m.r32(sm)); ++v) {
      const std::uint32_t p = m.r32(sm + 0xc) + std::uint32_t(v) * 0xc;
      for (std::uint32_t k = 0; k < 3; ++k) m.wf(p + 4 * k, float(double(m.rf(p + 4 * k)) * double(scale)));
    }
  }
}

}  // namespace afu::space
