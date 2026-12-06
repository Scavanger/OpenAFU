// Text on the away-team screen: the speech box, the status line and the choice list.
//
// Speech box (lib/newwins.cpp 0x1e3d0), measured in the original's screen (Gatekeeper, Riker):
// frame from dialog.mrg pictures 0..7 (8x8 corners TL TR BL BR, edges top bottom left right), black
// inside; box at (181,54), width = the longest line (font2) + 53 rounded up to 8, height 64 + 24 per
// line; lines 24 apart from x = box + 37, the first at y = box + 35 - 8 * (lines - 1); lines wrap at
// 300 pixels; the speaker's small head (SMHD….SPR) in dialog.mrg picture 8 at (158,71), the head
// anchored at (186,125) (talking: animation 2). A line stays up until clock + (length / 12) * 150, or a click.
// Status line: font2 at (0,402), e.g. "Look at stasis field".
// Choice list: not measured yet (a plain framed list).
#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "afu/away/load.h"
#include "afu/bitmaps.h"
#include "afu/palette.h"
#include "afu/sprite/render.h"

namespace afu::away {

struct SpeechArt {
  std::vector<IndexedBitmap> dialog;  // dialog.mrg
  Font font;                          // font2.fon (blue)
  Font small;                         // font0.fon
  std::uint8_t fill = 0;              // the box's inside (black)
};

std::optional<SpeechArt> load_speech_art(const LoadedRoom& r);
std::uint8_t nearest(const FullPalette& pal, int r, int g, int b);
int text_width(const Font& f, const std::string& s);
std::vector<std::string> wrap(const Font& f, const std::string& text, int width);
void draw_text(sprite::Canvas& c, const Font& f, int x, int y, const std::string& s, std::uint8_t ink = 0);
// A framed box (dialog.mrg frame) at (left, top) of the given size, filled.
void draw_frame(sprite::Canvas& c, const SpeechArt& art, int left, int top, int width, int height);
// The speech box with these lines; `portrait`: the speaker's head (already placed at the anchor above).
// `left`, `top`: where the box was last left (loader id 1); `bottom`: the lowest its bottom may reach.
void draw_speech(sprite::Canvas& c, const SpeechArt& art, const std::vector<std::string>& lines, Actor* portrait,
                 SpriteBank& bank, int left = 181, int top = 54, int bottom = 211);
inline std::vector<std::string> speech_lines(const SpeechArt& art, const std::string& text) { return wrap(art.font, text, 300); }  // 0x5efac wraps at 320 with the box's margins
inline constexpr int kSpeechHeadX = 186, kSpeechHeadY = 125;
void draw_status(sprite::Canvas& c, const SpeechArt& art, const std::string& text);
// 0x1ffb2: a question box with buttons (the communicator's "Hail" / "Ignore"); returns the buttons' boxes
inline constexpr int kRequesterTextDown = 34, kRequesterIconDown = 33, kRequesterLabelDown = 1;
std::vector<std::array<int, 4>> draw_requester(sprite::Canvas& c, const SpeechArt& art, const std::string& text,
                                               const std::vector<std::string>& buttons, Actor* icon, SpriteBank& bank,
                                               std::uint8_t square, int left = 320, int top = 200);
// A list of choices from the bottom of the picture up; returns the boxes (left, top, right, bottom).
std::vector<std::array<int, 4>> draw_choices(sprite::Canvas& c, const SpeechArt& art, const std::vector<std::string>& choices);
// How long a line stays up, in clock units (0x1e3d0).
inline std::int32_t speech_time(const std::string& text) { return std::int32_t(text.size() / 12) * 150 + 150; }

}  // namespace afu::away
