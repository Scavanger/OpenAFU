// SPDX-License-Identifier: GPL-3.0-or-later
// The original's button and widget timers (lib 0x285a7..0x2abf8): a button lights for a moment
// when pressed and goes out by itself, a blinking button changes picture every 0x91 clock units,
// a slider springs back. Each timer (a due time against the game clock 0x159554) is first pulled
// back to now when it is more than 0x110d away (a load or a long pause).
#pragma once
#include <cstdint>

#include "afu/space/mem.h"
#include "afu/space/pipeline.h"

namespace afu::space {

// 0x28c01: a lit button (+1) whose time (+4) has come goes out (0x28ca2: its area cleared, the up
// picture +0x38, due again in 0x48); returns 1 then.
bool button_ready(Mem& m, std::uint32_t button);
// 0x292cc: a pressed slider (+0) whose time has come springs back (0x2935b); returns 1 then.
bool slider_ready(Mem& m, std::uint32_t slider);
// 0x28d24: a blinking button: each 0x91 clock units the other picture (+0x38 / +0x3c).
void button_blink(Mem& m, std::uint32_t button);
// 0x28956: a filled box (+0 lit) goes out when its time (+0x18) comes (0x32073), due again in 0x24.
void box_timer(Mem& m, std::uint32_t box);
// 0x2900e: a toggle button (+0x48 latched): unlatched it releases its system switch (+0x40:
// 0x96e6e / 0x96ea7) when its time comes; latched it blinks, and its release engages (0x97545(0)).
void toggle_button(Mem& m, Fallback& fallback, std::uint32_t button);
// 0x2935b: the slider springs back (its two pictures, its timer cleared).
void slider_release(Mem& m, std::uint32_t slider);
// 0x2abf8: the buttons grouped behind one (ring through +0x44): each one's sound (+0x24) played
// again if it has stopped (0x225b8 / 0x22350 at the volume [0x102ac4]), its timer started now.
void refresh_group(Mem& m, Fallback& fallback, std::uint32_t first);
// 0x28429: the next key event (GetKeyEvent 0x28500, the platform's) into the record at 0x20fb7c
// (+0 key, +4 ascii, +8 shift bits, +0xc 0x20fb6c for a 0xfedc.... event); returns the record.
std::uint32_t read_key_event(Mem& m, Fallback& fallback);
// 0x285a7: the next key of a key event (+0xc: a string of key indexes ended by 0xff, read one at a
// time into the table 0x1031a4; else the pending +8): its record pointer, kept at 0x1032bc.
std::uint32_t next_key(Mem& m, std::uint32_t event);

}  // namespace afu::space
