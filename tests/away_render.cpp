// SPDX-License-Identifier: GPL-3.0-or-later
// Check tool for the native sprite drawing: takes a machine snapshot of the original game (AFURAW02,
// written by afu-dos-run with the "ms:n" event), draws the screen's background and every sprite window
// from the snapshot's sprite structures with the native renderer, and writes a picture to compare
// with the original's own picture at the same moment.
//
// usage: afu-away-render snapshot background.scr standard.pal out.ppm
#include <cstdio>
#include <cstring>
#include <string>
#include <map>
#include <memory>
#include <vector>

#include "afu/background.h"
#include "afu/file_io.h"
#include "afu/palette.h"
#include "afu/sprite.h"
#include "afu/sprite/player.h"
#include "afu/sprite/render.h"

namespace {

constexpr std::uint32_t kShift = 0x7ff0000;

struct Snapshot {
  struct Run { std::uint32_t addr, size; std::vector<std::uint8_t> data; };
  std::vector<Run> runs;
  const Run* find(std::uint32_t a) const {
    for (const Run& r : runs) if (a >= r.addr && a < r.addr + r.size) return &r;
    return nullptr;
  }
  std::uint8_t u8(std::uint32_t a) const {
    const Run* r = find(a);
    return r && !r->data.empty() ? r->data[a - r->addr] : 0;
  }
  std::uint32_t u32(std::uint32_t a) const { return std::uint32_t(u8(a) | u8(a + 1) << 8 | u8(a + 2) << 16 | u8(a + 3) << 24); }
  std::int32_t i32(std::uint32_t a) const { return std::int32_t(u32(a)); }
  // The bytes from `from` up to `to` (within one run).
  std::span<const std::uint8_t> span(std::uint32_t from, std::uint32_t to) const {
    const Run* r = find(to);
    if (!r || r->data.empty()) return {};
    if (from < r->addr) from = r->addr;
    return std::span<const std::uint8_t>(r->data).subspan(from - r->addr, to - from);
  }
};

std::optional<Snapshot> load_snapshot(const char* path) {
  auto file = afu::read_file(path);
  if (!file || file->size() < 12 || std::memcmp(file->data(), "AFURAW02", 8) != 0) return std::nullopt;
  const std::vector<std::uint8_t>& d = *file;
  auto u32 = [&](std::size_t p) { std::uint32_t v; std::memcpy(&v, &d[p], 4); return v; };
  Snapshot s;
  std::size_t p = 12;
  for (std::uint32_t n = u32(8), i = 0; i < n; ++i) {
    Snapshot::Run r{u32(p), u32(p + 4), {}};
    const bool data = d[p + 8] != 0;
    p += 9;
    if (data) {
      r.data.assign(d.begin() + std::ptrdiff_t(p), d.begin() + std::ptrdiff_t(p + r.size));
      p += r.size;
    }
    s.runs.push_back(std::move(r));
  }
  return s;
}

// Pictures straight from the sprite data in the snapshot's memory.
class SnapshotPictures : public afu::sprite::PictureSource {
 public:
  explicit SnapshotPictures(const Snapshot& s) : s_(s) {}
  const afu::sprite::Picture* picture(std::uint32_t data) override {
    if (!data) return nullptr;
    auto it = cache_.find(data);
    if (it != cache_.end()) return it->second.get();
    const std::uint32_t block = data - 0x10;
    std::unique_ptr<afu::sprite::Picture> pic;
    if (const Snapshot::Run* run = s_.find(block); run && !run->data.empty()) {
      // reference pictures (type 3) point back into the same file: the decoder gets the whole run
      std::span<const std::uint8_t> bytes(run->data);
      if (auto img = afu::decode_sprite_image(bytes, block - run->addr)) pic = std::make_unique<afu::sprite::Picture>(afu::sprite::make_picture(*img));
    }
    const afu::sprite::Picture* r = pic.get();
    cache_.emplace(data, std::move(pic));
    return r;
  }

 private:
  const Snapshot& s_;
  std::map<std::uint32_t, std::unique_ptr<afu::sprite::Picture>> cache_;
};

}  // namespace

int main(int argc, char** argv) {
  if (argc < 5) {
    std::fprintf(stderr, "usage: %s snapshot background.scr standard.pal out.ppm\n", argv[0]);
    return 2;
  }
  auto snap = load_snapshot(argv[1]);
  auto bg_file = afu::read_file(argv[2]);
  auto pal_file = afu::read_file(argv[3]);
  if (!snap || !bg_file || !pal_file) { std::fprintf(stderr, "cannot read the inputs\n"); return 2; }
  auto global = afu::parse_half_palette(*pal_file);
  auto bg = global ? afu::parse_background(*bg_file, *global) : std::nullopt;
  if (!bg) { std::fprintf(stderr, "bad background or palette\n"); return 2; }

  afu::sprite::Canvas canvas;
  std::copy(bg->pixels.begin(), bg->pixels.end(), canvas.pixels.begin());

  SnapshotPictures pictures(*snap);
  const std::int32_t count = snap->i32(0x18a640 + kShift);
  int drawn = 0, skipped = 0;
  for (std::int32_t i = 0; i < count; ++i) {
    const std::uint32_t w = snap->u32(0x18a644 + kShift + 4 * std::uint32_t(i));
    // sprite windows: the draw event (8) goes to the sprite draw handler 0x26358
    const std::int32_t handlers = snap->i32(w + 0x28);
    const std::uint32_t table = snap->u32(w + 0x30);
    bool sprite = false;
    for (std::int32_t k = 0; k < handlers && k < 32; ++k)
      if (snap->u8(table + 0x14 * std::uint32_t(k)) == 8 && snap->u32(table + 0x14 * std::uint32_t(k) + 0x10) == 0x26358 + kShift) sprite = true;
    if (!sprite) continue;
    std::vector<std::uint8_t> s(afu::sprite::spr::kSize);
    for (std::uint32_t k = 0; k < s.size(); ++k) s[k] = snap->u8(w + k);
    std::int16_t box[4] = {};
    if (const std::uint32_t b = snap->u32(w + afu::sprite::spr::kBuffer))
      for (int k = 0; k < 4; ++k) box[k] = std::int16_t(snap->u8(b + 4 + 2 * std::uint32_t(k)) | snap->u8(b + 5 + 2 * std::uint32_t(k)) << 8);
    if (afu::sprite::draw_sprite(canvas, s, pictures, box)) ++drawn; else ++skipped;
  }
  std::FILE* f = std::fopen(argv[4], "wb");
  std::fprintf(f, "P6\n640 480\n255\n");
  for (std::uint8_t v : canvas.pixels) {
    const afu::Rgb& c = bg->palette[v];
    const std::uint8_t rgb[3] = {c.r, c.g, c.b};
    std::fwrite(rgb, 1, 3, f);
  }
  std::fclose(f);
  // the palette indices too, to compare with the original's screen buffer
  if (std::FILE* raw = std::fopen((std::string(argv[4]) + ".raw").c_str(), "wb")) {
    std::fwrite(canvas.pixels.data(), 1, canvas.pixels.size(), raw);
    std::fclose(raw);
  }
  std::printf("sprites drawn %d, not drawn (path not ported) %d\n", drawn, skipped);
  return 0;
}
