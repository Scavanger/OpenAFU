// SPDX-License-Identifier: GPL-3.0-or-later
// The star charts (astro/universe.cpp 0x5b678): astro.db, 512 sectors of 20 light years in an
// 8 x 8 x 8 cube (sector = x + 8 y + 64 z), each with its star systems, its other things in
// space and its special places; sector.ast holds the sectors' names.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace afu::astro {

// A star system (0x44 bytes): +4 its number in the charted-systems flags, +6 kind, +0xc position
// (light years from the universe's corner), +0x1c name, +0x20 flags, +0x22/+0x23 set from its list B
// place, +0x24 star class (/10: the picture), +0x26 size; +0x30/+0x34/+0x38 texts; +0x40 its special place (list B) when it has one.
struct StarSystem {
  std::int16_t id = 0;
  std::uint8_t kind = 0;
  std::int32_t seed = 0;        // +8: srand seed of its planets and texts
  std::int32_t x = 0, y = 0, z = 0;
  std::string name;
  std::uint8_t flags = 0;       // 1 white dwarf, 2 binary, 4 has a place of list B, 8 that place is kind 0x83, 0x10 ...
  std::int16_t star_class = 0;  // +0x24
  std::int16_t size = 0;        // +0x26
  std::string text[3];          // +0x30, +0x34, +0x38 ("" for none)
  std::uint8_t place_kind = 0;  // +0x23 (list B +6)
  std::uint8_t place_byte = 0;  // +0x22 low byte as list B +0x23 sets it
  int place = -1;               // index in Universe::places_b
  std::vector<std::uint8_t> raw;  // the 0x44 bytes as stored
};

// Something in a sector that is not a star system (0x28 bytes): +4 number, +6 kind, +0xc position,
// +0x1c name, +0x24 its colour (table 0x160458 by kind).
struct SpaceThing {
  std::int16_t id = 0;
  std::uint8_t kind = 0;
  std::int32_t x = 0, y = 0, z = 0;
  std::string name;
  std::vector<std::uint8_t> raw;
};

// A special place (lists A and B, 0x24 bytes): +6 kind, +0xc position, +0x1c name, +0x20 sector
// (list A: +0x20 int; list B: short +0x20 sector, byte +0x22 system, byte +0x23).
struct SpecialPlace {
  std::uint8_t kind = 0;
  std::int32_t x = 0, y = 0, z = 0;
  std::string name;
  std::int32_t sector = -1;
  int system = -1;
  std::uint8_t extra = 0;
  std::vector<std::uint8_t> raw;
};

struct Sector {
  std::int32_t index = 0;
  std::int32_t alignment = 0;  // +0x10: 0 Federation, 1 Romulan, 2 neutral zone, 3 Z'Tarnis Nebula, 4 nonaligned
  std::vector<StarSystem> systems;
  std::vector<SpaceThing> things;
  std::vector<int> specials;   // indices in Universe::places_a (+0x1c / +0xc)
  std::string text;            // +0x20 ("" for none)
  std::vector<std::uint8_t> raw;  // the 0x24-byte header
};

struct Universe {
  std::vector<Sector> sectors;          // 0x200
  std::vector<SpecialPlace> places_a;   // list A (+0x1c of their sector)
  std::vector<SpecialPlace> places_b;   // list B (+0x40 of their system)
  std::vector<std::string> sector_names;  // sector.ast (0x48ec6)
  const std::string& sector_name(int sector) const;
};

std::optional<Universe> load_universe(const std::vector<std::uint8_t>& astro_db, const std::vector<std::uint8_t>& sector_ast);

inline int sector_index(int sx, int sy, int sz) { return sx + sy * 8 + sz * 64; }  // 0x5e675

}  // namespace afu::astro
