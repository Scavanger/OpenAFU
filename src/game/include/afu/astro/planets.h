// SPDX-License-Identifier: GPL-3.0-or-later
// A star system's planets and moons (astro/universe.cpp 0x5bada and its helpers 0x5ba01, 0x5cf55,
// 0x5d355, 0x5dbac, 0x5dee1, 0x5dcce): the game does not store them; it makes them again each time
// from the system's seed with the C library's rand, so the same system always has the same planets.
// Also the texts the info panel shows for a star, a planet and a moon (0x5c20f, 0x5c6b6, 0x5c84e).
#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "afu/astro/universe.h"

namespace afu::astro {

// The C library's random numbers (0xb1b57 rand, 0xb1b79 srand) and 0xafc1c: rand's low byte scaled
// to 0..n.
struct Random {
  std::uint32_t state = 1;
  void seed(std::uint32_t s) { state = s; }
  int rand() {
    state = state * 0x41c64e6du + 0x3039u;
    return int(state >> 16 & 0x7fff);
  }
  int upto(int n) { return int((std::uint32_t(rand() & 0xff) * std::uint32_t(std::uint16_t(n)) + 0x80u) >> 8) & 0xffff; }
};

// A distance from the star in hours, minutes and seconds (0x5db1c)
struct Orbit {
  int s = 0, m = 0, h = 0;
  int seconds() const { return h * 3600 + m * 60 + s; }
};

struct Moon {         // 0x28 bytes
  int seed = 0;       // +8
  Orbit orbit;        // +0xc
  std::string name;   // +0x1c
  std::uint8_t flags = 0;  // +0x20: 0x10 inhabited
  int type = 8;       // +0x22: class letter (0x5ed87)
};

struct Planet {       // 0x34 bytes
  int index = 0;      // +0
  std::uint8_t state = 0;  // +4: 2 scanned (the system's charted flags, bit 5 + index)
  int seed = 0;       // +8
  Orbit orbit;        // +0xc
  std::string name;   // +0x1c
  std::uint8_t flags = 0;  // +0x20: 1 an asteroid belt beyond it, 2 rings, 0x10 inhabited
  int ordinal = 0;    // +0x22: its place among the orbits (0x16053a)
  int type = 8;       // +0x24: 0..15 (the texts of 0x159e68)
  std::vector<Moon> moons;  // +0x28 count, +0x30
};

// 0x5ba01: how many planets the system has
int planet_count(const StarSystem& st);
// 0x5bada: the planets as made fresh; `known` is the system's charted flags (+0x6e2 of the state)
std::vector<Planet> make_planets(const StarSystem& st, std::uint16_t known);

// 0x5eac5 / 0x5ebfe: "G2", "4.5"
std::string star_class_text(int star_class);
std::string magnitude_text(int magnitude);

// The info panel's texts (before wrapping)
std::string star_text(const StarSystem& st, std::uint16_t known, const std::string& place);  // 0x5c20f (place: its list B place's name)
std::string planet_text(const StarSystem& st, const Planet& p, std::uint16_t known);  // 0x5c6b6 ("" when none)
std::span<const char* const> planet_texts();  // 0x159e68: by planet type
std::string moon_text(const Moon& m);                                       // 0x5c84e
int inhabited_planets(const StarSystem& st, const std::vector<Planet>& planets, std::uint16_t known);  // 0x5ce7a

}  // namespace afu::astro
