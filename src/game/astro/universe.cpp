// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/astro/universe.h"

#include <cstring>

namespace afu::astro {
namespace {

std::int32_t i32(const std::vector<std::uint8_t>& d, std::size_t at) {
  std::int32_t v = 0;
  if (at + 4 <= d.size()) std::memcpy(&v, &d[at], 4);
  return v;
}
std::int16_t i16(const std::vector<std::uint8_t>& d, std::size_t at) {
  std::int16_t v = 0;
  if (at + 2 <= d.size()) std::memcpy(&v, &d[at], 2);
  return v;
}
std::string text_at(const std::vector<std::uint8_t>& d, std::size_t pool, std::int32_t off) {
  if (off < 0) return {};
  const std::size_t at = pool + std::size_t(off);
  if (at >= d.size()) return {};
  const char* p = reinterpret_cast<const char*>(&d[at]);
  return std::string(p, strnlen(p, d.size() - at));
}

}  // namespace

const std::string& Universe::sector_name(int sector) const {
  static const std::string kNone;
  return sector >= 0 && std::size_t(sector) < sector_names.size() ? sector_names[std::size_t(sector)] : kNone;
}

std::optional<Universe> load_universe(const std::vector<std::uint8_t>& d, const std::vector<std::uint8_t>& names) {
  constexpr int kSectors = 0x200;
  if (d.size() < 0x4800) return std::nullopt;
  Universe u;
  u.sectors.resize(kSectors);
  std::size_t systems_total = 0, things_total = 0;
  for (int k = 0; k < kSectors; ++k) {
    Sector& s = u.sectors[std::size_t(k)];
    const std::size_t h = std::size_t(k) * 0x24;
    s.raw.assign(d.begin() + std::ptrdiff_t(h), d.begin() + std::ptrdiff_t(h + 0x24));
    s.index = i32(d, h);
    s.alignment = i32(d, h + 0x10);
    systems_total += std::size_t(std::max(0, i32(d, h + 4)));
    things_total += std::size_t(std::max(0, i32(d, h + 8)));
  }
  const std::size_t systems_at = 0x4800, things_at = systems_at + systems_total * 0x44;
  const std::size_t lists_at = things_at + things_total * 0x28;
  if (lists_at + 8 > d.size()) return std::nullopt;
  const int count_a = i32(d, lists_at), count_b = i32(d, lists_at + 4);
  const std::size_t a_at = lists_at + 8, b_at = a_at + std::size_t(count_a) * 0x24;
  const std::size_t pool = b_at + std::size_t(count_b) * 0x24;
  if (pool > d.size()) return std::nullopt;
  auto place = [&](std::size_t at, bool list_b) {
    SpecialPlace p;
    p.raw.assign(d.begin() + std::ptrdiff_t(at), d.begin() + std::ptrdiff_t(at + 0x24));
    p.kind = d[at + 6];
    p.x = i32(d, at + 0xc);
    p.y = i32(d, at + 0x10);
    p.z = i32(d, at + 0x14);
    p.name = text_at(d, pool, i32(d, at + 0x1c));
    if (list_b) {
      p.sector = i16(d, at + 0x20);
      p.system = d[at + 0x22];
      p.extra = d[at + 0x23];
    } else {
      p.sector = i32(d, at + 0x20);
    }
    return p;
  };
  for (int k = 0; k < count_a; ++k) u.places_a.push_back(place(a_at + std::size_t(k) * 0x24, false));
  for (int k = 0; k < count_b; ++k) u.places_b.push_back(place(b_at + std::size_t(k) * 0x24, true));
  std::size_t sys = systems_at, thing = things_at;
  for (int k = 0; k < kSectors; ++k) {
    Sector& s = u.sectors[std::size_t(k)];
    const std::size_t h = std::size_t(k) * 0x24;
    for (int n = 0; n < i32(d, h + 4); ++n, sys += 0x44) {
      StarSystem st;
      st.raw.assign(d.begin() + std::ptrdiff_t(sys), d.begin() + std::ptrdiff_t(sys + 0x44));
      st.id = i16(d, sys + 4);
      st.kind = d[sys + 6];
      st.seed = i32(d, sys + 8);
      st.x = i32(d, sys + 0xc);
      st.y = i32(d, sys + 0x10);
      st.z = i32(d, sys + 0x14);
      st.name = text_at(d, pool, i32(d, sys + 0x1c));
      st.flags = d[sys + 0x20];
      st.star_class = i16(d, sys + 0x24);
      st.size = i16(d, sys + 0x26);
      for (int t = 0; t < 3; ++t) st.text[t] = text_at(d, pool, i32(d, sys + 0x30 + std::size_t(t) * 4));
      s.systems.push_back(std::move(st));
    }
    for (int n = 0; n < i32(d, h + 8); ++n, thing += 0x28) {
      SpaceThing t;
      t.raw.assign(d.begin() + std::ptrdiff_t(thing), d.begin() + std::ptrdiff_t(thing + 0x28));
      t.id = i16(d, thing + 4);
      t.kind = d[thing + 6];
      t.x = i32(d, thing + 0xc);
      t.y = i32(d, thing + 0x10);
      t.z = i32(d, thing + 0x14);
      t.name = text_at(d, pool, i32(d, thing + 0x1c));
      s.things.push_back(std::move(t));
    }
    s.text = text_at(d, pool, i32(d, h + 0x20));
  }
  // 0x5b678: list A belongs to its sector (+0x1c, +0xc = 1); list B marks its system (+0x20 |= 4,
  // | 8 for kind 0x83; +0x22 = its +0x23, +0x23 = its kind; +0x40 = it)
  for (std::size_t k = 0; k < u.places_a.size(); ++k) {
    const int sector = u.places_a[k].sector;
    if (sector >= 0 && sector < kSectors) u.sectors[std::size_t(sector)].specials.push_back(int(k));
  }
  for (std::size_t k = 0; k < u.places_b.size(); ++k) {
    const SpecialPlace& p = u.places_b[k];
    if (p.sector < 0 || p.sector >= kSectors) continue;
    auto& systems = u.sectors[std::size_t(p.sector)].systems;
    if (p.system < 0 || std::size_t(p.system) >= systems.size()) continue;
    StarSystem& st = systems[std::size_t(p.system)];
    st.flags |= 4;
    if (p.kind == 0x83) st.flags |= 8;
    st.place_byte = p.extra;
    st.place_kind = p.kind;
    st.place = int(k);
  }
  // sector.ast: one name per line
  std::string line;
  for (std::size_t k = 0; k < names.size(); ++k) {
    const char c = char(names[k]);
    if (c == '\r') continue;
    if (c == '\n') {
      u.sector_names.push_back(line);
      line.clear();
    } else {
      line += c;
    }
  }
  if (!line.empty()) u.sector_names.push_back(line);
  return u;
}

}  // namespace afu::astro
