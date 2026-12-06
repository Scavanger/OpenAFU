// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/away/savegame.h"

#include <cstring>

namespace afu::away {

namespace {
struct Reader {
  std::span<const std::uint8_t> d;
  std::size_t at = 0;
  bool ok = true;
  const std::uint8_t* take(std::size_t n) {
    if (!ok || at + n > d.size()) { ok = false; return nullptr; }
    const std::uint8_t* p = d.data() + at;
    at += n;
    return p;
  }
  std::uint32_t u32() { const auto* p = take(4); std::uint32_t v = 0; if (p) std::memcpy(&v, p, 4); return v; }
  std::int32_t i32() { return std::int32_t(u32()); }
};
std::int32_t rd32(const std::vector<std::uint8_t>& v, std::size_t at) { std::int32_t x; std::memcpy(&x, &v[at], 4); return x; }
}  // namespace

std::optional<SaveGame> parse_savegame(std::span<const std::uint8_t> file) {
  if (file.size() < 11 || std::memcmp(file.data(), "STTNG_GAME", 11) != 0) return std::nullopt;
  SaveGame s;
  Reader f{file, 11};
  for (auto& b : s.blocks) {
    f.u32();
    const std::uint32_t size = f.u32();
    if (size < 4) return std::nullopt;
    const auto* p = f.take(size - 4);
    if (!p) return std::nullopt;
    b.assign(p, p + size - 4);
  }
  // object diffs (0xae294 / 0xac08c)
  Reader r{s.blocks[6]};
  if (r.u32() != 0x1010101) return std::nullopt;
  s.clock = r.i32();
  for (;;) {
    const std::uint32_t type = r.u32();
    if (!r.ok) return std::nullopt;
    if (type == 0xffffffff) break;
    std::size_t n = 0;
    switch (type) {
      case 1: n = 0x34; break;
      case 2: n = 0xe4; break;
      case 4: n = 0x24; break;
      case 8: n = 0x1c; break;
      case 0x10: n = 0x38; break;
      default: n = 0;  // the original reads nothing for other types
    }
    SaveDiff d;
    d.type = type;
    if (n) {
      const auto* p = r.take(n);
      if (!p) return std::nullopt;
      d.rec.assign(p, p + n);
      d.id = rd32(d.rec, 0);
    }
    s.diffs.push_back(std::move(d));
  }
  if (r.u32() != 0x10101010) return std::nullopt;
  if (const auto* p = r.take(1)) s.world_flag = *p;
  s.phaser_setting = r.i32();
  s.current = r.i32();
  s.world4 = r.i32();
  s.screen = r.i32();
  s.sector = r.i32();
  s.world28 = r.i32();
  s.world2c = r.i32();
  s.world30 = r.i32();
  s.world34 = r.i32();
  s.world38 = r.i32();
  for (auto [magic, q] : {std::pair{0x40404040u, &s.queue0}, std::pair{0x4040404u, &s.queue1}}) {
    if (r.u32() != magic) return std::nullopt;
    const std::uint32_t n = r.u32();
    for (std::uint32_t k = 0; k < n && r.ok; ++k) {
      std::array<std::uint8_t, 0x18> e{};
      if (const auto* p = r.take(0x18)) std::memcpy(e.data(), p, 0x18);
      q->push_back(e);
    }
  }
  if (r.u32() != 0x2020202) return std::nullopt;
  for (auto& list : s.objects) {
    for (;;) {
      const auto* p = r.take(0xe4);
      if (!p) return std::nullopt;
      std::vector<std::uint8_t> rec(p, p + 0xe4);
      if (rd32(rec, 0) == -1) break;
      list.push_back(std::move(rec));
    }
  }
  {  // loader block
    Reader l{s.blocks[8]};
    for (;;) {
      const std::int32_t id = l.i32();
      if (!l.ok || id == -1) break;
      const std::size_t n = id == 2 ? 0x20 : id == 4 ? 1 : 4;
      const auto* p = l.take(n);
      if (!p) break;
      if (id == 5) std::memcpy(&s.phaser_slot, p, 4);
      if (id == 3) std::memcpy(&s.autowarp, p, 4);
      if (id == 4) s.warp_films = std::int8_t(*p);
      if (id == 0) {
        std::memcpy(&s.choice_x, p, 2);
        std::memcpy(&s.choice_y, p + 2, 2);
      }
      if (id == 1) {
        std::memcpy(&s.speech_x, p, 2);
        std::memcpy(&s.speech_y, p + 2, 2);
      }
    }
  }
  if (r.u32() != 0x20202020) return std::nullopt;
  for (;;) {
    const std::int32_t kind = r.i32(), id = r.i32();
    if (!r.ok) return std::nullopt;
    if (kind == 0x11) break;
    if (id != -1) s.listed.push_back({kind, id});
  }
  s.tail.assign(s.blocks[6].begin() + std::ptrdiff_t(r.at), s.blocks[6].end());
  return s;
}

std::vector<RegionRecord> parse_region_records(const SaveGame& s) {
  std::vector<RegionRecord> out;
  Reader r{s.blocks[3]};
  for (;;) {
    const std::uint32_t n = r.u32();
    if (!r.ok || n == 0xffffffff || n < 12) break;
    const auto* p = r.take(n);
    if (!p) break;
    RegionRecord rec;
    std::memcpy(&rec.sector, p, 4);
    std::memcpy(&rec.screen, p + 4, 4);
    std::int32_t count;
    std::memcpy(&count, p + 8, 4);
    if (count < 0 || std::uint32_t(count) + 12 > n) continue;
    rec.states.assign(p + 12, p + 12 + count);
    rec.extra.assign(p + 12 + count, p + n);
    out.push_back(std::move(rec));
  }
  return out;
}

std::vector<std::uint8_t> build_savegame(const std::array<std::vector<std::uint8_t>, 9>& blocks) {
  static const char kTags[9][4] = {"GNT", "GNT", "GNT", "GNT", "GNT", "GNT", "GNT", "ONT", "ONT"};
  std::vector<std::uint8_t> out(std::begin("STTNG_GAME"), std::end("STTNG_GAME"));
  for (std::size_t k = 0; k < 9; ++k) {
    out.insert(out.end(), kTags[k], kTags[k] + 4);
    const std::uint32_t size = std::uint32_t(blocks[k].size() + 4);
    out.insert(out.end(), reinterpret_cast<const std::uint8_t*>(&size), reinterpret_cast<const std::uint8_t*>(&size) + 4);
    out.insert(out.end(), blocks[k].begin(), blocks[k].end());
  }
  return out;
}

const SaveDiff* find_diff(const SaveGame& s, std::int32_t id, std::uint32_t type, std::int32_t sector) {
  for (const SaveDiff& d : s.diffs) {
    if (d.type != type || d.id != id || d.rec.empty()) continue;
    if ((type == 8 || type == 0x10) && rd32(d.rec, 0x10) != sector) continue;
    return &d;
  }
  return nullptr;
}

}  // namespace afu::away
