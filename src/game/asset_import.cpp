// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/asset_import.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <set>

#include "afu/sprite.h"
#include "afu/subtitles.h"

namespace afu {
namespace {

std::string lower(std::string s) {
  for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32);
  return s;
}

bool is_picture_block(const SpriteBlock& b) { return b.name == "COMP" || b.name == "SCOM"; }

// Where a LIST entry points: the block, and how far into it.
std::pair<std::size_t, std::uint32_t> target(const Sprite& s, std::uint32_t offset) {
  const auto it = std::upper_bound(s.blocks.begin(), s.blocks.end(), offset, [](std::uint32_t o, const SpriteBlock& b) { return o < b.offset; });
  if (it == s.blocks.begin()) return {0, 0xffffffffu};
  return {std::size_t(it - s.blocks.begin()), offset - (it - 1)->offset};
}

// For two files with the same layout.
bool same_sprite_pictures(std::span<const std::uint8_t> a, std::span<const std::uint8_t> b) {
  const auto x = parse_sprite(a), y = parse_sprite(b);
  for (std::size_t k = 0; x && y && k < x->blocks.size(); ++k) {
    if (!is_picture_block(x->blocks[k])) continue;
    const auto p = decode_sprite_image(a, x->blocks[k].offset), q = decode_sprite_image(b, y->blocks[k].offset);
    if (p.has_value() != q.has_value() || (p && (p->pixels != q->pixels || p->blank() != q->blank()))) return false;
  }
  return true;
}

bool similar(std::uint32_t a, std::uint32_t b) { return a != 0 && b != 0 && std::max(a, b) * 2 <= std::min(a, b) * 3; }

// The library computer's buttons (compute1.pic 6..11, each at rest and pressed). The German release left them in
// English and the French one's cannot be read, but both have them translated in the panel they are drawn on
// (compupnl.ast, 384 bytes of palette before the picture). So their lettering is taken from there: at rest it lies in
// the panel at these places, pressed one pixel further left. False if these are not the files known.
bool computer_buttons(std::vector<IndexedBitmap>& pictures, const std::vector<std::uint8_t>& panel) {
  constexpr std::size_t kPalette = 384, kWidth = 640;
  constexpr struct { std::size_t picture, y; } kButtons[] = {{6, 369}, {8, 402}, {10, 433}};
  constexpr std::size_t kX = 490;
  if (pictures.size() != 14 || panel.size() != kPalette + kWidth * 480) return false;
  for (const auto& b : kButtons)
    for (const std::size_t pressed : {0, 1})
      if (pictures[b.picture + pressed].width != 121 || pictures[b.picture + pressed].height != 43) return false;
  for (const auto& b : kButtons)
    for (const std::size_t pressed : {0, 1})
      for (std::size_t y = 8; y < 34; ++y)
        for (std::size_t x = 8; x < 112; ++x)
          pictures[b.picture + pressed].pixels[y * 121 + x] = panel[kPalette + (b.y + y) * kWidth + kX + x + pressed];
  return true;
}

}  // namespace

bool same_sprite_layout(std::span<const std::uint8_t> a, std::span<const std::uint8_t> b) {
  const auto x = parse_sprite(a), y = parse_sprite(b);
  if (!x || !y || x->blocks.size() != y->blocks.size() || x->list_offsets.size() != y->list_offsets.size()) return false;
  for (std::size_t k = 0; k < x->blocks.size(); ++k) {
    const SpriteBlock &p = x->blocks[k], &q = y->blocks[k];
    if (p.name != q.name || p.well_formed != q.well_formed) return false;
    if (p.name == "LIST") continue;  // (offsets: compared below)
    if (is_picture_block(p)) {
      if (x->block_dword(p, 0) != y->block_dword(q, 0) || x->block_dword(p, 1) != y->block_dword(q, 1)) return false;
      if (decode_sprite_image(a, p.offset) && !decode_sprite_image(b, q.offset)) return false;
      continue;
    }
    if (p.length != q.length || p.offset + std::size_t(p.length) > a.size() || q.offset + std::size_t(q.length) > b.size()) return false;
    if (!std::equal(a.begin() + p.offset, a.begin() + p.offset + p.length, b.begin() + q.offset)) return false;
  }
  for (std::size_t k = 0; k < x->list_offsets.size(); ++k)
    if (target(*x, x->list_offsets[k]) != target(*y, y->list_offsets[k])) return false;
  return true;
}

std::vector<std::uint8_t> write_mrg(const std::vector<IndexedBitmap>& pictures) {
  std::vector<std::uint8_t> out;
  auto u16 = [&](std::size_t v) { out.push_back(std::uint8_t(v)); out.push_back(std::uint8_t(v >> 8)); };
  auto u32 = [&](std::size_t v) { u16(v & 0xffff); u16(v >> 16); };
  u16(pictures.size());
  std::size_t at = 2 + 4 * pictures.size() + 4;
  for (const auto& p : pictures) { u32(at); at += 4 + p.pixels.size(); }
  u32(at);
  for (const auto& p : pictures) {
    u16(p.width);
    u16(p.height);
    out.insert(out.end(), p.pixels.begin(), p.pixels.end());
  }
  return out;
}

std::optional<IndexedBitmap> fit_picture(const IndexedBitmap& original, const IndexedBitmap& other) {
  if (original.width == other.width && original.height == other.height) return other;
  if (!similar(original.width, other.width) || !similar(original.height, other.height)) return std::nullopt;
  const int w = int(original.width), h = int(original.height), ow = int(other.width), oh = int(other.height);
  // calls f(place in the original, pixel of the other) where they overlap with the other at (dx, dy)
  auto overlap = [&](int dx, int dy, auto f) {
    for (int y = std::max(0, dy); y < std::min(h, dy + oh); ++y)
      for (int x = std::max(0, dx); x < std::min(w, dx + ow); ++x)
        f(std::size_t(y * w + x), other.pixels[std::size_t((y - dy) * ow + x - dx)]);
  };
  long best = -1;
  int best_x = 0, best_y = 0;
  for (int dy = std::min(0, h - oh); dy <= std::max(0, h - oh); ++dy)
    for (int dx = std::min(0, w - ow); dx <= std::max(0, w - ow); ++dx) {
      long same = 0;
      overlap(dx, dy, [&](std::size_t at, std::uint8_t v) { same += original.pixels[at] == v; });
      if (same > best) { best = same; best_x = dx; best_y = dy; }
    }
  IndexedBitmap out = original;
  overlap(best_x, best_y, [&](std::size_t at, std::uint8_t v) { out.pixels[at] = v; });
  return out;
}

PackAssets import_assets(const std::vector<std::string>& names, const GameFileReader& original,
                         const std::vector<std::string>& other_names, const GameFileReader& other) {
  PackAssets out;
  std::set<std::string> here, there;
  for (const auto& n : names) here.insert(lower(n));
  for (const auto& n : other_names) there.insert(lower(n));
  for (const std::string& n : there) {
    const auto dot = n.find('.');
    if (dot == n.npos || n.find('/') != n.npos) continue;
    const std::string ext = n.substr(dot);
    if (ext == ".sub") {
      const auto f = other(n);
      if (!f) continue;
      auto list = parse_sub({reinterpret_cast<const char*>(f->data()), f->size()});
      for (auto& s : list) s.text = cp437_to_utf8(s.text);
      if (list.empty()) continue;
      const std::string srt = write_srt(list);
      out.files.push_back({"films/" + n.substr(0, dot) + ".srt", {srt.begin(), srt.end()}});
      ++out.films;
      continue;
    }
    const bool mrg = ext == ".mrg", spr = ext == ".spr", whole = ext == ".pic" || ext == ".ast" || ext == ".img" || ext == ".rm";
    if ((!mrg && !spr && !whole) || !here.count(n)) continue;
    const auto a = original(n);
    auto b = other(n);
    if (!a || !b || *a == *b) continue;
    if (mrg || n == "compute1.pic") {
      auto p = parse_mrg(*a);
      const auto q = parse_mrg(*b);
      if (!p || !q || p->size() != q->size()) { out.lines.push_back("picture left out, not the same kind of file: " + n); continue; }
      bool changed = false;
      for (std::size_t k = 0; k < p->size(); ++k) {
        const auto fitted = fit_picture((*p)[k], (*q)[k]);
        if (!fitted) { out.lines.push_back("picture left out, another size: " + n + " " + std::to_string(k)); continue; }
        if ((*q)[k].width != (*p)[k].width || (*q)[k].height != (*p)[k].height) out.lines.push_back("picture fitted to the original's size: " + n + " " + std::to_string(k));
        changed |= fitted->pixels != (*p)[k].pixels;
        (*p)[k] = *fitted;
      }
      if (!changed) continue;
      b = write_mrg(*p);
    } else if (spr ? !same_sprite_layout(*a, *b) : a->size() != b->size()) {
      out.lines.push_back("picture left out, not the same kind of file: " + n);
      continue;
    } else if (spr && same_sprite_pictures(*a, *b)) {  // only packed differently
      continue;
    }
    out.files.push_back({"graphics/" + n, std::move(*b)});
    ++out.pictures;
  }
  const auto find = [&](const char* path) { return std::find_if(out.files.begin(), out.files.end(), [&](const PackFile& f) { return f.path == path; }); };
  if (const auto panel = find("graphics/compupnl.ast"); panel != out.files.end() && find("graphics/compute1.pic") == out.files.end())
    if (const auto f = original("compute1.pic"))
      if (auto p = parse_mrg(*f); p && computer_buttons(*p, panel->bytes)) {
        out.files.push_back({"graphics/compute1.pic", write_mrg(*p)});
        ++out.pictures;
        out.lines.push_back("the computer's buttons were made from its panel: compute1.pic");
      }
  return out;
}

bool write_assets(const std::filesystem::path& pack, const std::vector<PackFile>& files) {
  std::error_code ec;
  for (const PackFile& f : files) {
    const auto path = pack / f.path;
    if (std::filesystem::exists(path, ec)) continue;
    std::filesystem::create_directories(path.parent_path(), ec);
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(f.bytes.data()), std::streamsize(f.bytes.size()));
    out.close();
    if (!out) return false;
  }
  return true;
}

}  // namespace afu
