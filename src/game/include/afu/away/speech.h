// Text on the away-team screen: the speech box, the status line and the choice list.
//
// Speech box (lib/newwins.cpp 0x1e3d0), measured in the original's screen (Gatekeeper, Riker):
// frame from dialog.mrg pictures 0..7 (8x8 corners TL TR BL BR, edges top bottom left right), black
// inside; box at (181,54), width = the longest line (font2) + 53 rounded up to 8, height 64 + 24 per
// line; lines 24 apart from x = box + 37, the first at y = box + 35 - 8 * (lines - 1); lines wrap at
// 300 pixels; the speaker's small head (SMHD….SPR) in dialog.mrg picture 8 at (158,71), the head
// anchored at (186,125) (talking: animation 2). A line stays up until clock + (length / 12) * 150, or a click.
// Status line: font2 at (0,402), e.g. "Look at stasis field".
// Choice list (0x1f472, conversations 0x9ac1c, the replay list 0x60d19): see ChoiceBox.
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
std::vector<std::string> wrap(const Font& f, const std::string& text, int width);  // 0x5efac
std::vector<std::string> wrap_words(const Font& f, const std::string& text, int width);
void draw_text(sprite::Canvas& c, const Font& f, int x, int y, const std::string& s, std::uint8_t ink = 0);
// A framed box (dialog.mrg frame) at (left, top) of the given size, filled.
void draw_frame(sprite::Canvas& c, const SpeechArt& art, int left, int top, int width, int height);
// The speech box with these lines; `portrait`: the speaker's head (already placed at the anchor above).
// `left`, `top`: where the box was last left (loader id 1); `bottom`: the lowest its bottom may reach.
// Returns the box (left, top, right, bottom).
std::array<int, 4> draw_speech(sprite::Canvas& c, const SpeechArt& art, const std::vector<std::string>& lines, Actor* portrait,
                               SpriteBank& bank, int left = 181, int top = 54, int bottom = 480);
inline std::vector<std::string> speech_lines(const SpeechArt& art, const std::string& text) { return wrap(art.font, text, 320); }  // 0x1e3d0: 0x5efac(text, font, 0x140)
inline constexpr int kSpeechHeadX = 186, kSpeechHeadY = 125;
void draw_status(sprite::Canvas& c, const SpeechArt& art, const std::string& text);
// 0x1ffb2: a question box with buttons (the communicator's "Hail" / "Ignore"); returns the buttons' boxes
inline constexpr int kRequesterTextDown = 34, kRequesterIconDown = 33, kRequesterLabelDown = 1;
std::vector<std::array<int, 4>> draw_requester(sprite::Canvas& c, const SpeechArt& art, const std::string& text,
                                               const std::vector<std::string>& buttons, Actor* icon, SpriteBank& bank,
                                               std::uint8_t square, int left = 320, int top = 200, const Font* lit = nullptr,
                                               int mouse_x = -1, int mouse_y = -1, std::array<int, 4>* frame = nullptr);
// The choice list (lib/newwins.cpp 0x1f472): the choices wrapped, one under the other, in a framed box
// with the up/down button (dialog.mrg 0xb..0x10) on its right edge, scrolled a line at a time. The box
// sits where the player last left it (loader id 0, 0x102f14; default (400,300)). With a text area set
// (0x1ee3e, the viewscreen: (0x3f,0x182)-(0x209,0x1d8), button at (0x23e,0x1aa)) the list fills that
// area instead: no frame, the area cleared, buttons 0x19..0x1e.
struct ChoiceArea { int left, top, right, bottom, button_x, button_y; };
inline constexpr ChoiceArea kViewscreenArea{0x3f, 0x182, 0x209, 0x1d8, 0x23e, 0x1aa};
struct ExpandedChoices {
  struct Row { int choice, line, y; };
  std::vector<Row> rows;
  int pad = 0, indent = 0;
  int first = 0, last_start = 0;  // range of legal scroll positions, in wrapped rows
  float wheel = 0;
};
struct ChoiceBox {
  std::vector<std::vector<std::string>> lines;  // each choice wrapped (0x5efac)
  std::optional<ChoiceArea> area;
  std::optional<ExpandedChoices> expanded;
  int overhang() const { return expanded && !expanded->last_start ? 0 : 30; }
  int x = 0, y = 0, width = 0, height = 0;      // the box (frame included)
  int inner_w = 0, inner_h = 0;                 // the text window inside the frame
  int first_choice = 0, first_line = 0;         // the scroll position (+0x8c, +0x90)
  int pressed = -1;                             // button held: 0 up, 1 down
  int line_gap = 5;                             // between lines when drawn (+0x74; the holodeck sets 0 after the layout)
  // filled by draw_choice_box
  std::vector<std::array<int, 5>> regions;      // (left, top, right, bottom, choice) of each shown choice
  std::array<int, 4> up{}, down{};              // the buttons
  bool up_enabled = false, down_enabled = false;
};
ChoiceBox layout_choices(const SpeechArt& art, const std::vector<std::string>& choices, int x, int y,
                         std::optional<ChoiceArea> area = std::nullopt);
ChoiceBox layout_expanded_choices(const SpeechArt& art, const std::vector<std::string>& choices,
                                  int x, int y, int pad, int keep_choice = 0);
void scroll_choices(ChoiceBox& box, float rows);
int choice_shortcut(const ChoiceBox& box, int digit);
void draw_choice_box(sprite::Canvas& c, const SpeechArt& art, const Font* lit, ChoiceBox& box, int mouse_x, int mouse_y);
// A press: the choice picked (>= 0), -2 a button moved the list, -1 nothing.
int choice_box_press(ChoiceBox& box, int x, int y);
// How long a line stays up, in clock units (0x1e3d0).
inline std::int32_t speech_time(const std::string& text) { return std::int32_t(text.size() / 12) * 150 + 150; }

}  // namespace afu::away
