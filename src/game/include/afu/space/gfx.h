// SPDX-License-Identifier: GPL-3.0-or-later
// The panel drawing tools of the original's graphics library (0x329bc..0x36113): the text state
// (font 0x1052f8, style byte 0x10532e, colours 0x10532c / 0x10532d, saved at 0x105324..0x105332),
// text, sprites with a see-through colour (clip rectangle 0x1041a8..0x1041ae, see-through byte
// 0x1041b0) and the button pictures. The screen is the back buffer (rows 0x150350, pitch
// 0x105340, base 0x10534c).
#pragma once
#include <cstdint>

#include "afu/space/mem.h"
#include "afu/space/pipeline.h"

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
// With a language pack its translation is drawn instead, shortened if it would pass the column `right`.
void gfx_text(Mem& m, std::uint32_t x, std::uint32_t y, std::uint32_t text, std::uint32_t right = 639);
// 0x329bc: a sprite (words width, height, then bytes) centred on (x, y), clipped, the see-through
// byte skipped (0x32a00 clips, 0x32b3e copies; the clip results stay at 0x1041cc..0x1041da).
void draw_sprite(Mem& m, std::uint32_t x, std::uint32_t y, std::uint32_t sprite);
// 0x36113: a picture (words width, height, then bytes) with its top-left at (x, y), 0x0d see-through.
void put_picture(Mem& m, std::int32_t x, std::int32_t y, std::uint32_t picture);
// 0x315c7: a button's picture (+0x38 up, +0x3c down by byte +1) at (+8, +0xc), its rectangle marked.
void draw_button_picture(Mem& m, std::uint32_t button);

// The panel items (each a record drawn by its kind):
// 0x318a5 a label (+0x10 text at (+0+1, +4+2) in font 2), 0x3191d the same in font 0, colour 0xad;
// 0x317c4 a frame (words x0, y0, x1, y1, colour 0x84); 0x313bc / 0x3136a / 0x3174f / 0x314cc /
// 0x3143f pictures; 0x32073 a filled box; 0x31649 a button with a caption.
void draw_label(Mem& m, std::uint32_t label);
void draw_label_plain(Mem& m, std::uint32_t label);
void draw_frame(Mem& m, std::uint32_t frame);
void draw_switch_picture(Mem& m, std::uint32_t item);
void draw_still(Mem& m, std::uint32_t item);
void draw_slider_pictures(Mem& m, std::uint32_t item);
void draw_light(Mem& m, std::uint32_t light);
void draw_pair_pictures(Mem& m, std::uint32_t item);
void draw_cleared_box(Mem& m, std::uint32_t box);
void draw_caption_button(Mem& m, std::uint32_t button);
// 0x3228c: a gauge (+0 mark, +4 level, +0x10 x, +0x14 y, +0x18 flags, +0x28 picture, +0x2c extra):
// bars of 5 (0x32116 with flag 0x400), ten cells (0x31c7e 0x40, 0x31e3a 0x1000, 0x319a4 0x100) or
// the bar of 20 with the mark as a pointer and, with flag 0x200, the extra's +0x78 below.
void draw_gauge(Mem& m, std::uint32_t gauge);
// 0x328f5(x, y, text): text in font 2, its 100 x 20 box marked.
void draw_text_box(Mem& m, std::uint32_t x, std::uint32_t y, std::uint32_t text);
// 0x31144: every shown item of a list (count, then 0x54-byte entries: +0 shown, +0x1c kind,
// +0x20 record); an unknown kind is reported (MonoPrint) and ends the list.
void draw_items(Mem& m, Fallback& fallback, std::uint32_t list);

// 0x333ad(width, height, source, out): a packed picture unpacked to out (a 16-bit width and height,
// then the pixels). Source header dword: type in the high half, a default colour in the low byte.
// Type 4: raw bytes, the header's byte see-through (skipped); 3: the picture is the header's
// address minus the next dword (then type 1 or 2); 2: runs and literals in 10/13/18-bit codes;
// 1: a delta coder (colour steps from the last colour, runs, default-colour rows). Hand asm,
// ported register for register: whole dwords are stored past the end of short runs, and the run
// filler 0x33115 leaves its computed jump address in 0x103f84.
void unpack_picture(Mem& m, std::uint32_t width, std::uint32_t height, std::uint32_t source, std::uint32_t out);

}  // namespace afu::space
