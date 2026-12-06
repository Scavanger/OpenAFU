// SPDX-License-Identifier: GPL-3.0-or-later
// The spinning planet picture (astro/fractal.cpp 0x58614-0x5b1f0): a 256 x 168 surface map made from a
// planet's type and seed (midpoint displacement 0x588fb, bands 0x5a182/0x5a2ff/0x5a569, craters
// 0x5999a, clouds 0x5a6e9), a palette of 0x80 colours (0x58de8) and a 120 x 120 sphere looking up the
// map (0x5a9ea), turned by the clock (0x5af40) and drawn by 0x5abf4.
#pragma once
#include <array>
#include <cstdint>
#include <vector>

namespace afu::astro {

struct PlanetPicture {
  int type = -1, seed = -1;             // what it shows (0x210748, 0x21074c)
  std::vector<std::uint8_t> map;        // +0x14 + 4: 0x10000 bytes, rows of 256 (168 used)
  std::array<std::uint8_t, 0x180> palette{};  // +0x184: 0x80 colours, 6 bits each (index 0 is not used)
  std::vector<std::uint8_t> image;      // +0x14 + 0xa808: 120 x 120, kept between frames
  std::int16_t turn = 0;                // +0x1a
  bool sphere = false;                  // +2
  std::array<std::array<std::int16_t, 120>, 60> lon{};  // +0x94: map column per pixel (-1 outside)
  std::array<std::int16_t, 60> lat{};   // +0x1c: map row per pixel row
};

// 0x58a35: makes the map and palette for a planet or moon of `type` (0..15) with `seed`.
void make_planet_picture(PlanetPicture& p, int type, int seed);
// 0x5abf4: draws the sphere turned by p.turn into p.image; `outside` > 0 fills outside the disc
// with that colour, 0 leaves those pixels as they were.
void draw_planet_picture(PlanetPicture& p, int outside);

}  // namespace afu::astro
