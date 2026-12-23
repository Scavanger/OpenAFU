// SPDX-License-Identifier: GPL-3.0-or-later
// The pause menu (main/adminmnu.cpp). Positions are the original's: the windows of 0x115fe are relative to
// the menu sprite's left (112) and top (0); clicks in the list window (0x1093f) use screen coordinates.
#include "afu/language.h"
#include "afu/away/pause_menu.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <limits>

#include "afu/away/panel.h"
#include "afu/away/speech.h"

namespace afu::away {
namespace {

constexpr int kLeft = 112;            // the menu sprite's left (anchored at (320,480))
constexpr int kListLeft = 0x3e + kLeft, kListTop = 0x28;  // list window (0x3e,0x28)-(0x166,0xf5)
constexpr int kListRight = 0x166 + kLeft, kListBottom = 0xf5;

// text placement found against the original's screens
constexpr int kHeaderDx = -2, kHeaderDy = 6, kNameDx = 0, kNameDy = 1;

struct Box { int x0, y0, x1, y1; };
bool in(const Box& b, int x, int y) { return x >= b.x0 && x <= b.x1 && y >= b.y0 && y <= b.y1; }
Box rel(int x0, int y0, int x1, int y1) { return {x0 + kLeft, y0, x1 + kLeft, y1}; }
const Box kLoad = rel(0x2d, 0xfd, 0x93, 0x10f), kSave = rel(0x10f, 0xfe, 0x174, 0x10f);
const Box kNew = rel(0x2d, 0x11c, 0x92, 0x12d), kQuit = rel(0x111, 0x11c, 0x176, 0x12d);
const Box kSound = rel(0x22, 0x141, 0xb0, 0x16b), kText = rel(0x22, 0x171, 0xb0, 0x19b);
const Box kDifficulty = rel(0xb8, 0x142, 0x180, 0x16d), kResume = rel(0x108, 0x1ae, 0x180, 0x1d7);
const Box kList = {kListLeft, kListTop, kListRight, kListBottom}, kCancelWin = rel(0xa6, 0x10c, 0x101, 0x11d);

// Opaque copy (0x32b99).
void copy(sprite::Canvas& c, const IndexedBitmap& b, int x, int y) {
  for (std::uint32_t row = 0; row < b.height; ++row)
    for (std::uint32_t col = 0; col < b.width; ++col) {
      const int tx = x + int(col), ty = y + int(row);
      if (tx >= 0 && tx < c.width && ty >= 0 && ty < c.height)
        c.put(tx, ty, b.pixels[row * b.width + col]);
    }
}

void set_picture_set(PauseMenu& m, LoadedRoom& r, int set) {  // 0x24492
  if (!m.sprite) return;
  start_animation(*r.bank, *m.sprite, set);
  Room scratch;
  scratch.clock = r.room.clock;
  scratch.actors.push_back(std::move(*m.sprite));
  update(scratch, *r.bank);
  m.sprite = std::move(scratch.actors[0]);
}

void read_index(PauseMenu& m, const std::vector<std::uint8_t>* idx) {  // 0x10010
  for (int k = 0; k < 9; ++k) {
    char b[32];
    std::snprintf(b, sizeof b, "Save Game %d", k + 1);
    m.names[std::size_t(k)] = b;
  }
  if (!idx || idx->size() < 0x117) return;
  for (int k = 0; k < 9; ++k) {
    const char* p = reinterpret_cast<const char*>(idx->data()) + k * 0x1f;
    m.names[std::size_t(k)] = std::string(p, strnlen(p, 0x1f));
  }
}

void back_to_main(PauseMenu& m, LoadedRoom& r) {  // 0x108be (after the lit picture)
  set_picture_set(m, r, 0);
  m.header = "Game paused";
  m.state = 0;
}

void beep(PauseMenu& m, const char* name) { m.play.emplace_back(name); }

}  // namespace

bool open_pause_menu(PauseMenu& m, LoadedRoom& r, const std::vector<std::uint8_t>* index_file, bool pause, bool away,
                     std::int32_t clock) {
  if (m.pictures.empty()) {
    auto f = find_game_file(r.folders, "adminmnu.mrg");
    if (!f) return false;
    auto pics = parse_mrg(*f);
    if (!pics || pics->size() < 29) return false;
    m.pictures = std::move(*pics);
    if (auto ff = find_game_file(r.folders, "font2.fon")) m.list_font = language::font(*ff);
    if (auto ff = find_game_file(r.folders, "font3.fon")) m.header_font = language::font(*ff);
  }
  m.sprite = make_static(r, "adminmnu.spr", 320, 480);
  if (!m.sprite) return false;
  set_picture_set(m, r, 0);
  m.extended = false;
  m.first = 0;
  m.wheel = 0;
  m.numbers.clear();
  m.names.resize(9);
  read_index(m, index_file);
  m.header = "Game paused";
  m.pause = pause;
  m.away = away;
  m.state = 0;
  m.slot = 0;
  m.top.fill(0);
  m.top[0] = 2;
  m.bottom.fill(0);
  m.bottom[0] = 2;
  m.light_due = 0;
  m.pending = MenuAction::None;
  m.lit_picture = -1;
  m.pressed_button = -1;
  m.text_changed = m.sound_changed = false;
  (void)clock;
  beep(m, "rgcd.mac");
  return true;
}

void extend_slots(PauseMenu& m, const std::vector<ExtraSlot>& slots) {
  m.extended = true;
  m.names.resize(9);
  m.numbers.clear();
  for (int i = 1; i <= 9; ++i) m.numbers.push_back(i);
  int next = 10;
  for (const auto& slot : slots) {
    m.names.push_back(slot.name);
    m.numbers.push_back(slot.number);
    if (slot.number == next && next < std::numeric_limits<int>::max()) ++next;
  }
  m.numbers.push_back(next);
  m.names.emplace_back("+ New save");
}

int slot_number(const PauseMenu& m) {
  return m.extended ? m.numbers.at(std::size_t(m.slot)) : m.slot + 1;
}

void scroll_slots(PauseMenu& m, float steps) {
  if (!m.extended || (m.state != 1 && m.state != 3) || m.pending != MenuAction::None) return;
  m.wheel += steps;
  const int rows = int(m.wheel);
  m.wheel -= float(rows);
  const int last = int(m.names.size()) - 9 - (m.state == 1);
  m.first = std::clamp(m.first + rows, 0, last);
  if (m.state == 3 && (m.slot < m.first || m.slot >= m.first + 9)) {
    m.slot = -1;  // Enter must never overwrite a slot the player cannot see.
    m.header = "Select slot to save";
  }
}

void pause_menu_tick(PauseMenu& m, LoadedRoom& r, std::int32_t clock) {
  (void)r;
  if (m.light_due < clock) {  // 0x11e06: the light strips move every 0x14 (0x1139a)
    m.light_due = clock + 0x14;
    auto run = [](auto& c) {
      bool any = false;
      for (int i = int(c.size()) - 1; i >= 0; --i) {
        if (c[std::size_t(i)] == 0) continue;
        --c[std::size_t(i)];
        if (c[std::size_t(i)] != 0 && i + 1 < int(c.size())) c[std::size_t(i) + 1] = 2;
        any = true;
      }
      if (!any) c[0] = 2;
    };
    m.shown_top = m.top;
    m.shown_bottom = m.bottom;
    run(m.top);
    run(m.bottom);
  }
}

void pause_menu_draw(sprite::Canvas& c, PauseMenu& m, LoadedRoom& r) {
  if (!m.sprite) return;
  sprite::draw_sprite(c, m.sprite->s, *r.bank);
  auto pic = [&](int i) -> const IndexedBitmap& { return m.pictures[std::size_t(i)]; };
  // the light strips (0x1139a): 18 dim, 19 middle, 20 bright
  for (std::size_t i = 0; i < m.shown_top.size(); ++i) copy(c, pic(18 + m.shown_top[i]), 155 + 13 * int(i), 15);
  for (std::size_t i = 0; i < m.shown_bottom.size(); ++i) copy(c, pic(18 + m.shown_bottom[i]), 303 + 13 * int(i), 388);
  // TEXT ON / OFF (0x104bd), difficulty (0x10593; disabled while there is an away team), RESUME
  const bool text_down = m.pressed_button == 0;
  copy(c, pic(m.text_on ? (text_down ? 15 : 14) : (text_down ? 13 : 12)), 144, 370);
  if (m.away) copy(c, pic(28), 294, 323);
  else copy(c, pic(6 + 2 * std::clamp(m.difficulty, 0, 2) + (m.pressed_button == 1)), 294, 323);
  if (m.pause) copy(c, pic(m.pressed_button == 2 ? 17 : 16), 374, 431);
  // the header (0x10e86): grey, centred in (0xd8,0x15)-(0x178,0x25)
  if (m.header_font && !m.header.empty()) {
    std::string header = m.header;
    if (m.extended && (m.state == 1 || m.state == 3) && m.slot < 0) {
      if (m.state == 3 && m.first == 0) header = "Scroll for new save";
      else if (m.first || m.names.size() > 10)
        header = std::to_string(m.first + 1) + "-" + std::to_string(m.first + 9) + " " + language::pack.get("of", "panel") + " " +
                 std::to_string(m.names.size() - (m.state == 1));
    }
    header = language::pack.get(header);
    const int w = text_width(*m.header_font, header);
    draw_text(c, *m.header_font, 0xd8 + kLeft + (0xa0 - w) / 2 + kHeaderDx, 0x15 + kHeaderDy, header);
  }
  if (m.state >= 1 && m.state <= 3 && m.list_font) {  // 0x10f5f: the nine slots
    for (int k = 0; k < 9; ++k) {
      const int row = m.first + k;
      const bool chosen = row == m.slot && m.state != 1;
      std::string name = chosen && m.extended && m.state == 3 ? m.draft : m.names[std::size_t(row)];
      if (chosen) {
        const int p = m.state == 2 ? (k == 8 ? 5 : 3) : (k == 8 ? 4 : 2);
        if (m.state == 3) name += "_  ";
        blit(c, pic(p), 163, 50 + 21 * k);
      }
      const Font& f = chosen && m.header_font ? *m.header_font : *m.list_font;
      draw_text(c, f, kListLeft + kNameDx, kListTop + 0x15 * (k + 1) + kNameDy - (chosen ? 1 : 0), name);
    }
  }
  if (m.state == 4) {  // sound levels: SOUND LEVELS lit, the two columns of bars
    copy(c, pic(22), 144, 322);
    const int a = m.effects_volume * 0xa2 / 0x7fff, b = m.music_volume * 0xa2 / 0x7fff;
    for (int y = 0xed; y > 0x50; y -= 6) {
      copy(c, pic(y < 0xf0 - a ? 23 : 24), 176, y);
      copy(c, pic(y < 0xf0 - b ? 23 : 24), 334, y);
    }
  }
  if (m.lit_picture >= 0) copy(c, pic(m.lit_picture), m.lit_x, m.lit_y);
}

MenuAction pause_menu_press(PauseMenu& m, LoadedRoom& r, int x, int y, std::int32_t clock) {
  if (m.pending != MenuAction::None || m.lit_picture >= 0) return MenuAction::None;
  auto lit = [&](int picture, int px, int py, MenuAction then) {
    m.lit_picture = picture;
    m.lit_x = px;
    m.lit_y = py;
    m.pending = then;
    m.pending_at = clock + 0x123 / 10;  // 0x14804(1)
  };
  // the list window and the CANCEL window (0x1093f)
  if (in(kList, x, y) || in(kCancelWin, x, y)) {
    switch (m.state) {
      case 3: m.header = "Press Enter to save"; [[fallthrough]];
      case 1: {
        beep(m, "beep14.mac");
        bool hit = false;
        for (int k = 0; k < 9; ++k)
          if (kListTop + 0x12 + k * 0x15 < y && y < kListTop + 0x12 + (k + 1) * 0x15) {
            const int row = m.first + k;
            if (m.extended && m.state == 3 && m.slot != row)
              m.draft = row == int(m.names.size()) - 1 ? "" : m.names[std::size_t(row)];
            m.slot = row;
            hit = true;
            if (m.state == 1) {  // 0x10f5f: the slot shown chosen, 0.1 s, then loaded
              m.state = 2;
              m.pending = MenuAction::Load;
              m.pending_at = clock + 0x123 / 10;
            }
          }
        if (!hit && x > 0x112 && x < 0x16c && y > 0x10d && y < 0x180) lit(25, 0x112, 0x10d, MenuAction::Close);  // CANCEL
        return MenuAction::None;
      }
      case 4:
        set_volume_at(m, x, y);
        return MenuAction::None;
      case 5:
      case 6:
        beep(m, "beep14.mac");
        if (x > 0xbc && x < 0x11a && y > 0xa8 && y < 0xb9) lit(27, 0xbc, 0xa8, m.state == 5 ? MenuAction::NewGame : MenuAction::Quit);
        else if (x > 0x165 && x < 0x1c7 && y > 0xa8 && y < 0xb9) lit(26, 0x165, 0xa8, MenuAction::Close);
        return MenuAction::None;
      default: break;
    }
  }
  // the buttons (0x10811 ...): they act on the press
  auto goto_state = [&](int set, int state, const char* header) {
    beep(m, "beep7.mac");
    set_picture_set(m, r, set);
    if (m.extended) {
      m.slot = -1;
      m.first = 0;
      m.wheel = 0;
    }
    m.state = state;
    m.header = header;
  };
  if (in(kLoad, x, y)) { goto_state(1, 1, "Select game to load"); return MenuAction::None; }
  if (m.pause && in(kSave, x, y)) { goto_state(2, 3, "Select slot to save"); return MenuAction::None; }
  if (in(kNew, x, y)) { goto_state(3, 5, "Start new game"); return MenuAction::None; }
  if (in(kQuit, x, y)) { goto_state(4, 6, "Quit game"); return MenuAction::None; }
  if (in(kSound, x, y)) {  // 0x10793: a second press goes back
    if (m.state == 4) goto_state(0, 0, "Game paused");
    else goto_state(5, 4, "Select sound volume");
    return MenuAction::None;
  }
  if (in(kText, x, y)) { m.pressed_button = 0; return MenuAction::None; }
  if (!m.away && in(kDifficulty, x, y)) { m.pressed_button = 1; return MenuAction::None; }
  if (m.pause && in(kResume, x, y)) { m.pressed_button = 2; return MenuAction::None; }
  return MenuAction::None;
}

void set_volume_at(PauseMenu& m, int x, int y) {  // 0x1093f state 4 (also while the button is held)
  if (x >= 0x14f && x <= 0x1cc && y >= 0x52 && y <= 0xf2) {
    m.music_volume = (0xf4 - y) * 0x7fff / 0xa2;
    if (m.music_volume < 800) m.music_volume = 0;
    beep(m, "beep14.mac");
    m.sound_changed = true;
  } else if (x > 0xb0 && x < 0x12e && y > 0x51 && y < 0xf3) {
    m.effects_volume = (0xf4 - y) * 0x7fff / 0xa2;
    if (m.effects_volume < 800) m.effects_volume = 0;
    beep(m, "beep14.mac");
    m.sound_changed = true;
  }
}

MenuAction pause_menu_release(PauseMenu& m, int x, int y) {
  // the two-picture buttons (0x1c959) act when let go over them
  const int b = m.pressed_button;
  m.pressed_button = -1;
  if (b == 0 && in(kText, x, y)) {  // 0x104bd
    beep(m, "softbop.mac");
    m.text_on = !m.text_on;
    m.text_changed = true;
  }
  if (b == 1 && in(kDifficulty, x, y)) {  // 0x10593
    beep(m, "softbop.mac");
    m.difficulty = (m.difficulty + 1) % 3;
  }
  if (b == 2 && in(kResume, x, y)) {  // 0x106be
    beep(m, "softbop.mac");
    return MenuAction::Close;
  }
  return MenuAction::None;
}

MenuAction pause_menu_service(PauseMenu& m, LoadedRoom& r, std::int32_t clock) {
  if (m.pending == MenuAction::None || clock < m.pending_at) return MenuAction::None;
  const MenuAction a = m.pending;
  m.pending = MenuAction::None;
  m.lit_picture = -1;
  if (a == MenuAction::Close && m.state != 0 && m.state != 2) {  // NO / CANCEL: back to the main page (0x108be)
    back_to_main(m, r);
    return MenuAction::None;
  }
  if (a == MenuAction::Load) m.state = 1;  // stays on the list if the load fails
  return a;
}

MenuAction pause_menu_key(PauseMenu& m, int ch) {  // 0x11e46
  if (ch == 27) return MenuAction::Close;
  if (m.state != 3 || m.slot < 0 || m.pending != MenuAction::None) return MenuAction::None;
  std::string& name = m.extended ? m.draft : m.names[std::size_t(m.slot)];
  if (ch == 8) {
    if (!name.empty()) name.pop_back();
  } else if (ch == 13) {
    if (m.extended) {
      if (name.empty()) name = "Save Game " + std::to_string(slot_number(m));
      m.names[std::size_t(m.slot)] = name;
    }
    return MenuAction::Save;
  } else if (name.size() < 0x1e && m.list_font && text_width(*m.list_font, name) <= 0x100) {
    // printable (ctype 0x102880 bit 8) except [ \ ] @ ^ ` { | } ~
    const bool printable = ch >= 0x20 && ch < 0x7f;
    const bool excluded = (ch >= 0x5b && ch <= 0x5e) || ch == 0x40 || ch == 0x60 || (ch >= 0x7b && ch <= 0x7e);
    if (printable && !excluded) name += char(ch);
  }
  return MenuAction::None;
}

std::vector<std::uint8_t> pause_menu_index(const PauseMenu& m) {
  std::vector<std::uint8_t> out(0x117, 0);
  for (int k = 0; k < 9; ++k) {
    const std::string& n = m.names[std::size_t(k)];
    std::memcpy(out.data() + k * 0x1f, n.data(), std::min<std::size_t>(n.size(), 0x1e));
  }
  return out;
}

}  // namespace afu::away
