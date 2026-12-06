// SPDX-License-Identifier: GPL-3.0-or-later
// The Enterprise's systems (engineer/gl.cpp, engineer/damage.cpp) and save block 7 (space/space.cpp
// 0x8275a: 0x81ab1 writes, 0x81f3e reads).
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace afu::engineering {

// unit types (+0x20)
enum UnitType : int {
  kPhaser = 1, kTorpedo = 2, kImpulse = 3, kWarp = 4, kFusion = 5, kMatterAntimatter = 6, kShield = 7,
  kSensor = 8, kTractor = 9, kLifeSupport = 10, kComputer = 11, kEps = 13
};

// The 35 units, in the game's order (0x162a28): 0..7 shields, 8..12 sensors, 13..18 phaser arrays,
// 19..20 torpedoes, 21..22 tractors, 23 life support, 24..26 computer cores, 27..28 warp engines,
// 29..31 impulse engines, 32 EPS power grid, 33 fusion reactor, 34 matter/antimatter reactor.
enum Unit35 : int {
  kComputerCore1 = 24, kComputerCore2 = 25, kComputerCore3 = 26, kPortWarp = 27, kStarboardWarp = 28,
  kMainImpulse = 29, kPortImpulse = 30, kStarboardImpulse = 31, kEpsGrid = 32, kFusionReactor = 33, kWarpCore = 34
};

// A unit: 0x9c bytes in the original's layout (+0 name, ints from +0x20: type, −1, location, number,
// +0x30 strength now, +0x34 charge, +0x38 full strength, ... +0x60 / +0x64 repair, ...)
struct Unit {
  std::array<std::uint8_t, 0x9c> m{};
  std::string name() const;
  std::int32_t i32(std::size_t at) const;
  void set(std::size_t at, std::int32_t v);
};

struct ShipSystems {
  std::int32_t dc0 = 0;        // 0x210dc0
  std::int32_t encounter = -1; // 0x167f8c: the encounter waiting (combat)
  bool has_ship = true;
  std::array<std::uint8_t, 0x1e> name{};  // "Enterprise"
  std::int32_t kind = 2;                  // +0x50
  std::array<std::uint8_t, 0x68> power{}; // +0x58 (0x71eb4); its words 6, 13, 17 are the original's pointers
  std::array<std::uint8_t, 0x38> c0{};    // +0xc0
  std::vector<Unit> units;
  // after 0b0b0b0b
  std::uint8_t d60 = 0, d61 = 0;
  std::int32_t e94 = 0;
  std::uint8_t delegate = 1;             // 0x1896a0 +0xac: Geordi runs engineering
  std::uint8_t saved_delegate = 1;       // as the save had it (not used when loading)
  std::uint8_t a4_75 = 0, a4_74 = 0;     // 0x1896a4 +0x75 / +0x74 (read back into +0x1d)
  std::int32_t d5c = 0;                  // 0x210d5c
};

// 0x70513(0): a new Enterprise (units from the table, power block from 0x71eb4 at `clock`)
ShipSystems new_ship(std::int32_t clock);
// 0x81f3e: read save block 7 (units not stored keep the table's values); nullopt when it is not one
std::optional<ShipSystems> parse_space_block(std::span<const std::uint8_t> block, std::int32_t clock);
// 0x81ab1 (with 0x70220 / 0x71968 before it): write save block 7
std::vector<std::uint8_t> space_block(const ShipSystems& s);

// 0x6f1f1: a unit's strength in percent (chopped)
int unit_percent(const Unit& u);
// 0x6f223: the ship's overall readiness for warp (warp engines, reactors, impulse); 100 whole
int overall(const ShipSystems& s);
// 0x6f508: the best of the three computer cores, percent
int computer_cores(const ShipSystems& s);
// 0x43235: the fastest warp the engines allow, as 100 x warp (at most 0x3ac = 9.4)
int engine_limit(const ShipSystems& s);
// 0x70173 (with 0x6ed42(0, 0x100e, 1)): every unit back to the table's values (general result 7000)
void repair_all(ShipSystems& s, std::int32_t clock);

}  // namespace afu::engineering
