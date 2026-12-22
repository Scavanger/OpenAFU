// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/language.h"
#include "afu/away/side_controls.h"

namespace afu::away {
namespace {
using sprite::Canvas;

void outline(Canvas& c, int x, int y, int w, int h, std::uint8_t ink) {
  for (int i = 0; i < w; ++i) {
    c.put(x + i, y, ink);
    c.put(x + i, y + h - 1, ink);
  }
  for (int i = 0; i < h; ++i) {
    c.put(x, y + i, ink);
    c.put(x + w - 1, y + i, ink);
  }
}

// Render into an isolated room so drawing additional heads and equipment
// never advances the script's clock or random sequence.
sprite::Picture tile(LoadedRoom& r, std::optional<Actor> a, int anim, int x, int y, int w, int h,
                     const IndexedBitmap* back = nullptr) {
  Canvas c;
  std::fill(c.pixels.begin(), c.pixels.end(), kBitmapTransparent);
  if (back) blit(c, *back, 0, 400);
  if (a) {
    if (anim >= 0) start_animation(*r.bank, *a, anim);
    Room scratch;
    scratch.clock = r.room.clock;
    scratch.actors.push_back(std::move(*a));
    update(scratch, *r.bank);
    sprite::draw_sprite(c, scratch.actors[0].s, *r.bank);
  }
  sprite::Picture result{w, h, {}};
  for (int j = y; j < y + h; ++j) {
    const auto begin = c.pixels.begin() + j * c.width + x;
    result.pixels.insert(result.pixels.end(), begin, begin + w);
  }
  return result;
}
}  // namespace

const sprite::Picture& SideControls::icon(LoadedRoom& r, const Panel& panel, int id, bool portrait) {
  auto [it, added] = icons.try_emplace(id);
  if (added) {
    if (portrait)
      it->second = tile(r, make_portrait(r, id, 75, 476), 1, 47, 422, 60, 58, &panel.pictures[0]);
    else
      it->second = tile(r, make_static(r, icon_file(r, id), 267, 475), -1, 242, 427, 52, 48);
  }
  return it->second;
}

void SideControls::draw_hand(Canvas& c, int id, int x, int y) const {
  if (auto it = icons.find(id); it != icons.end()) sprite::draw(c, it->second, x - 26, y - 24);
}

void SideControls::arrange(bool wide, const Order& order) {
  columns = wide ? 3 : 1;
  // Keep one free destination even when every visible slot is occupied.
  const int count = int(std::count_if(order.begin(), order.end(), [](int id) { return id >= 0; }));
  const int slots = std::max(count + 1, int(order.size()));
  limit = std::max(0, (slots + columns - 1) / columns - (wide ? 8 : 12));
  scroll(0);
}

void SideControls::update_drag(Point point, const Order& order, int held) {
  if (source < 0 || dragging >= 0) return;
  const int item = at(order, source);
  if (item < 0 || (held >= 0 && held != item)) return;
  // A steady click should keep the action cursor and item visible until release.
  const int dx = point.x - origin.x, dy = point.y - origin.y;
  if (point.area != origin.area || dx * dx + dy * dy >= 36) dragging = item;
}

bool SideControls::move(Order& order, int from, int to) {
  if (at(order, from) < 0 || to < 0 || at(order, to) >= 0) return false;
  if (to >= int(order.size())) order.resize(to + 1, -1);
  std::swap(order[from], order[to]);
  while (!order.empty() && order.back() == -1) order.pop_back();
  return true;
}

SideControls::Hit SideControls::hit(Point p) const {
  if (p.area != sprite::AwayView::Area::Side) return {};
  for (const auto& b : boxes) {
    if (p.x < b.x || p.x >= b.x + b.w || p.y < b.y || p.y >= b.y + b.h) continue;
    auto result = b.hit;
    if (result.kind == Kind::Item) result.value += columns * top;
    return result;
  }
  return {};
}

void SideControls::draw(sprite::Layers& layers, LoadedRoom& r, const Panel& panel, const SpeechArt& art, const Font& lit,
                        const Order& order, const std::vector<Member>& team, int active, int hand, Point mouse) {
  const auto& view = layers.away;
  const bool wide = view.wide();
  const int right = view.panel;
  auto& c = layers.sides;
  c.width = 2 * right;
  c.height = view.rows;
  c.pixels.assign(c.width * c.height, 128);
  boxes.clear();
  arrange(wide, order);
  auto button = [&](Kind kind, int value, int x, int y, int w, int h) {
    boxes.push_back({{kind, value}, x, y, w, h});
    return mouse.area == sprite::AwayView::Area::Side && mouse.x >= x && mouse.x < x + w && mouse.y >= y && mouse.y < y + h;
  };
  if (!caps.width) {
    if (auto f = find_game_file(r.folders, "font5.fon")) heading = language::font(*f);
    caps = tile(r, make_static(r, "adminmnu.spr", 320, 480), 0, 155, 255, 329, 18);
  }
  const auto& title = heading ? *heading : lit;
  auto shown = [](const std::string& s) { return language::pack.get(s, "panel"); };
  auto center = [&](int x, int y, const std::string& text, const Font& f) {
    const std::string s = shown(text);
    draw_text(c, f, x - text_width(f, s) / 2, y, s);
  };
  auto tab = [&](int x, int y, const std::string& text, const std::string& count = "") {
    const std::string s = shown(text);
    draw_text(c, title, x + 18, y, s);
    const int end = count.empty() ? 165 : 140, start = 23 + text_width(title, s);
    if (!count.empty()) center(x + 154, y + 2, count, art.font);
    for (int j = 0; j < 18; ++j) {
      const auto* row = caps.pixels.data() + j * caps.width;
      for (int i = 0; i < 13; ++i) c.put(x + i, y + j, row[i]);
      for (int i = start; i < end; ++i) c.put(x + i, y + j, row[20]);
      for (int i = 0; i < 12; ++i) c.put(x + 168 + i, y + j, row[317 + i]);
    }
  };
  const auto& pics = panel.pictures;
  const auto& back = pics[0];
  auto crop = [&](int sx, int sy, int w, int h, int x, int y, int dest) {
    if (sx + w > int(back.width) || sy + h > int(back.height)) return;
    for (int j = 0; j < h; ++j)
      for (int i = 0; i < dest; ++i) c.put(x + i, y + j, back.pixels[(sy + j) * back.width + sx + i * w / dest]);
  };
  if (wide) {
    draw_frame(c, art, 4, 2, 212, 331);
    tab(20, 20, "AWAY TEAM");
    draw_frame(c, art, 4, 338, 212, 260);
    tab(20, 354, "ACTIONS");
    outline(c, 21, 502, 178, 1, 172);
    draw_frame(c, art, right + 4, 2, 212, 504);
    tab(right + 20, 17, "INVENTORY", std::to_string(order.size() - std::count(order.begin(), order.end(), -1)));
    draw_frame(c, art, right + 4, 510, 212, 88);
    tab(right + 20, 522, "PHASER");
  } else {
    for (int x : {0, right}) outline(c, x, 0, right, c.height, 130);
    center(32, 8, "TEAM", title);
    center(right + 32, 8, "ITEMS", title);
    center(32, 577, "PHASER", title);
    for (int y : {280, 437, 570}) outline(c, 6, y, 52, 2, 173);
  }

  constexpr const char* names[] = {"Picard", "Riker", "Data", "Troi", "Worf", "Crusher", "La Forge"};
  int row = 0;
  for (const Member& m : team) {
    if (row >= 4) break;
    const int x = wide ? 21 : 2, y = wide ? 52 + 67 * row : 34 + 60 * row;
    ++row;
    sprite::draw(c, icon(r, panel, m.id, true), x, y);
    const bool hover = m.enabled && button(Kind::Crew, m.id, x, y, wide ? 174 : 60, 58);
    if (m.id == active || hover) outline(c, x, y, 60, 58, m.id == active ? 144 : 173);
    if (m.health >= 0)
      for (int b = 0; b < 25; ++b) {
        const int level = 100 - 4 * b;
        for (int i = 0; i < 5; ++i) {
          c.put(x + 53 + i, y + 4 + 2 * b, m.health < level ? 132 : m.stun < level ? 196 : (i == 0 || i == 4 ? 162 : 163));
          c.put(x + 53 + i, y + 5 + 2 * b, 128);
        }
      }
    if (wide && m.id >= 0 && m.id <= kLaForge) {
      draw_text(c, m.id == active || hover ? lit : art.font, 96, y + 12, names[m.id]);
      if (m.id == active)
        draw_text(c, art.font, 96, y + 33, shown("Active"));
      else
        outline(c, 96, y + 40, 96, 1, 131);
    }
  }
  constexpr int modes[] = {13, 19, 17, 15};
  constexpr const char* labels[] = {"Look", "Use", "Talk", "Walk"};
  for (int k = 0; k < 4; ++k) {
    const int x = wide ? 47 + 89 * (k % 2) : 12, y = wide ? 388 + 59 * (k / 2) : 292 + 36 * k;
    const bool on =
        button(Kind::Action, k, wide ? x - 23 : 4, y - 3, wide ? 87 : 56, wide ? 53 : 35) || int(panel.mode) == k;
    blit(c, pics[modes[k] + int(on)], x, y);
    if (wide) center(x + 20, y + 31, labels[k], on ? lit : art.font);
  }
  const bool menu = button(Kind::Computer, 0, wide ? 24 : 3, wide ? 508 : 442, wide ? 85 : 58, wide ? 81 : 65);
  const bool hail = button(Kind::Hail, 0, wide ? 113 : 3, 508, wide ? 85 : 58, wide ? 81 : 59);
  blit(c, pics[menu ? 2 : 1], wide ? 43 : 9, wide ? 511 : 447);
  crop(193, 22, 43, 53, wide ? 134 : 10, wide ? 515 : 512, 43);
  if (wide) {
    center(66, 572, "Menu", menu ? lit : art.font);
    center(156, 572, "Hail", hail ? lit : art.font);
  }
  if (panel.has_phaser) {
    for (int k = 0; k < 16; ++k) {
      const int x = wide ? right + 22 + 11 * k : 5 + 14 * (k % 4), y = wide ? 550 : 605 + 22 * (k / 4);
      crop(413 + 14 * k, 2, 13, 16, x, y, wide ? 11 : 13);
      if (button(Kind::Phaser, k, x, y - 3, wide ? 11 : 14, 22) || panel.phaser_slot == k)
        outline(c, x - 1, y - 2, wide ? 12 : 15, 20, panel.phaser_slot == k ? 144 : 143);
    }
    if (wide) {
      draw_text(c, art.font, right + 21, 572, shown("Stun"));
      draw_text(c, art.font, right + 198 - text_width(art.font, shown("High")), 572, shown("High"));
    } else {
      constexpr const char* levels[] = {"Stun", "Low", "Medium", "High"};
      center(32, 695, levels[std::clamp(panel.phaser_slot, 0, 15) / 4], lit);
    }
  }
  const int pitch = wide ? (limit ? 50 : 56) : (limit ? 52 : 57);
  const int start = wide ? (limit ? 68 : 51) : (limit ? 61 : 37);
  if (hand >= 0) icon(r, panel, hand, false);  // the hand may come from an offscreen slot
  for (int i = 0; i < (wide ? 24 : 12); ++i) {
    const int x = right + (wide ? 22 + 61 * (i % columns) : 6), y = start + pitch * (i / columns);
    const int id = at(order, top * columns + i);
    const bool hover = button(Kind::Item, i, x, y, 52, 48);
    blit(c, pics[12], x, y);
    if (id >= 0) {
      const auto& picture = icon(r, panel, id, false);
      if (id != hand) sprite::draw(c, picture, x, y);
    }
    if (wide) {
      const int trim = limit ? 1 : 3;
      // The border around the original three slots in awayteam.mrg.
      crop(238, 27, 3, 48, x - 3, y, 3);
      crop(403, 27, 3, 48, x + 52, y, 3);
      for (int j = 0; j < trim; ++j) {
        crop(243, 23 + j, 1, 1, x - 3, y - trim + j, 58);
        crop(243, 75 + j, 1, 1, x - 3, y + 48 + j, 58);
      }
    }
    if ((hand >= 0 && hand == id) || (hover && (id >= 0 || hand >= 0)))
      outline(c, x - 2, y - 1, 56, 50, id < 0 ? 196 : hand >= 0 && id != hand ? 201 : 144);
  }
  if (limit) {
    for (int d : {-1, 1}) {
      const int y = d < 0 ? (wide ? 36 : 28) : (wide ? 468 : 687);
      const bool hover = button(Kind::Scroll, d, right, y, right, 30);
      const bool enabled = d < 0 ? top > 0 : top < limit;
      if (art.dialog.size() >= 17)
        blit(c, art.dialog[(d < 0 ? 11 : 14) + (!enabled ? 2 : hover ? 1 : 0)], right + (right - 59) / 2, y);
      else
        center(right + right / 2, y, d < 0 ? "Up" : "Down", art.font);
    }
  }
}
}  // namespace afu::away
