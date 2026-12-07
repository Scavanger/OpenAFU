// SPDX-License-Identifier: GPL-3.0-or-later
// The panel drawing tools of the original's graphics library (0x329bc..0x36113): the text state
// (font 0x1052f8, style byte 0x10532e, colours 0x10532c / 0x10532d, saved at 0x105324..0x105332),
// text, sprites with a see-through colour (clip rectangle 0x1041a8..0x1041ae, see-through byte
// 0x1041b0) and the button pictures. The screen is the back buffer (rows 0x150350, pitch
// 0x105340, base 0x10534c).
#pragma once
#include <cstdint>

#include "afu/space/mem.h"

namespace afu::space {

// 0x33d12 GfxSetColours(main, shadow).
void gfx_set_colours(Mem& m, std::uint8_t main, std::uint8_t shadow);
// 0x33d84 / 0x33db1: the font, style and colours saved / restored.
void gfx_save_state(Mem& m);
void gfx_restore_state(Mem& m);
// 0x33dde GfxSetTarget(n): the style from the high byte, the font from table 0x1052fc.
void gfx_set_target(Mem& m, std::uint16_t n);
// 0x33e04: a zero-ended string at (x, y) in the current font: a shadow first when the style has
// 0xc0 (one right; 0x40 also one down), byte fonts (flag 1 at font+7, 0x33e76) or bit fonts (0x33f6d).
void gfx_text(Mem& m, std::uint32_t x, std::uint32_t y, std::uint32_t text);
// 0x329bc: a sprite (words width, height, then bytes) centred on (x, y), clipped, the see-through
// byte skipped (0x32a00 clips, 0x32b3e copies; the clip results stay at 0x1041cc..0x1041da).
void draw_sprite(Mem& m, std::uint32_t x, std::uint32_t y, std::uint32_t sprite);
// 0x36113: a picture (words width, height, then bytes) with its top-left at (x, y), 0x0d see-through.
void put_picture(Mem& m, std::int32_t x, std::int32_t y, std::uint32_t picture);
// 0x315c7: a button's picture (+0x38 up, +0x3c down by byte +1) at (+8, +0xc), its rectangle marked.
void draw_button_picture(Mem& m, std::uint32_t button);

}  // namespace afu::space
