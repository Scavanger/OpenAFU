// SPDX-License-Identifier: GPL-3.0-or-later
// The away-team control panel; see afu/away/panel.h.
#include "afu/away/panel.h"

namespace afu::away {

namespace {

struct Button { Mode mode; int x, y, normal, lit; };
constexpr Button kButtons[] = {
    {Mode::Look, 108, 424, 13, 14}, {Mode::Use, 148, 424, 19, 20}, {Mode::Talk, 108, 451, 17, 18}, {Mode::Walk, 148, 451, 15, 16}};
constexpr int kSlotX[] = {242, 296, 350, 474, 528, 582};
constexpr int kSlotY = 427, kSlotW = 52, kSlotH = 48;

}  // namespace

void blit(sprite::Canvas& c, const IndexedBitmap& b, int x, int y) {
  for (std::uint32_t row = 0; row < b.height; ++row)
    for (std::uint32_t col = 0; col < b.width; ++col) {
      const std::uint8_t v = b.pixels[row * b.width + col];
      const int tx = x + int(col), ty = y + int(row);
      if (v != kBitmapTransparent && tx >= 0 && tx < c.width && ty >= 0 && ty < c.height)
        c.pixels[std::size_t(ty) * std::size_t(c.width) + std::size_t(tx)] = v;
    }
}

namespace {

const char* kPortraits[] = {"SMHDPCRD", "SMHDRIKR", "SMHDDATA", "SMHDTROI", "SMHDWORF", "SMHDBEVY", "SMHDGEOR"};

}  // namespace

std::optional<Actor> make_portrait(LoadedRoom& r, int who, int x, int y) {
  if (!r.icons.empty()) return make_static(r, icon_file(r, who), x, y);
  if (who < 0 || who > 6) return std::nullopt;
  return make_static(r, std::string(kPortraits[who]) + ".SPR", x, y);
}

std::optional<Actor> make_static(LoadedRoom& r, const std::string& file, int x, int y) {
  const int f = r.bank->load(file);
  if (f < 0) return std::nullopt;
  Actor a = make_actor(*r.bank, f, r.room.clock);
  move_to(a, x, y);
  start_animation(*r.bank, a, 0x4e);
  return a;
}

std::optional<Panel> load_panel(LoadedRoom& r) {
  auto f = find_game_file(r.folders, "awayteam.mrg");
  if (!f) return std::nullopt;
  auto pics = parse_mrg(*f);
  if (!pics || pics->size() < 22) return std::nullopt;
  Panel p;
  p.pictures = std::move(*pics);
  return p;
}

void set_portrait(Panel& p, LoadedRoom& r, int who) {
  // the portrait window is (50,426)-(98,477): the sprite's anchor is its bottom centre
  if (auto a = make_portrait(r, who, 75, 476)) p.portrait = std::move(a);
}

void add_item(Panel& p, LoadedRoom& r, const std::string& sprite_file) {
  if (p.items.size() >= std::size(kSlotX)) return;
  const int slot = int(p.items.size());
  if (auto a = make_static(r, sprite_file, kSlotX[slot] + kSlotW / 2 - 1, kSlotY + kSlotH)) p.items.push_back(std::move(*a));
}

void update(Panel& p, LoadedRoom& r) {
  // the panel's sprites animate like the room's (the portrait blinks)
  Room scratch;
  scratch.clock = r.room.clock;
  scratch.rand_state = r.room.rand_state;
  if (p.portrait) scratch.actors.push_back(std::move(*p.portrait));
  for (Actor& a : p.items) scratch.actors.push_back(std::move(a));
  update(scratch, *r.bank);
  r.room.rand_state = scratch.rand_state;
  std::size_t k = 0;
  if (p.portrait) p.portrait = std::move(scratch.actors[k++]);
  for (Actor& a : p.items) a = std::move(scratch.actors[k++]);
}

void draw(Panel& p, LoadedRoom& r, sprite::Canvas& c) {
  blit(c, p.pictures[0], 0, 400);
  blit(c, p.pictures[1], 0, 421);
  for (const Button& b : kButtons) blit(c, p.pictures[std::size_t(b.mode == p.mode ? b.lit : b.normal)], b.x, b.y);
  for (std::size_t s = p.items.size(); s < std::size(kSlotX); ++s) blit(c, p.pictures[12], kSlotX[s], kSlotY);
  if (p.portrait) sprite::draw_sprite(c, p.portrait->s, *r.bank);
  for (Actor& a : p.items) sprite::draw_sprite(c, a.s, *r.bank);
}

bool click(Panel& p, int x, int y) {
  for (const Button& b : kButtons) {
    const IndexedBitmap& pic = p.pictures[std::size_t(b.normal)];
    if (x >= b.x && x < b.x + int(pic.width) && y >= b.y && y < b.y + int(pic.height)) {
      p.mode = b.mode;
      return true;
    }
  }
  return y >= 400;
}

}  // namespace afu::away
