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

// One of the 70 engineering bars (0x161364: +0 marker, +4 level). Bar 2k is unit perm(k)'s repair bar,
// 2k+1 its power bar (perm: 0x164bac for k < 8, else k); the simulation keeps them up to date.
struct BarValue { std::int32_t marker = 0, level = 0; };

// A voice request from engineering (0x75090 plays at once, 0x75383 queues; ids index 0x164c4c)
struct VoiceRequest { int id; bool flag; bool queued; };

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

  // not saved: the simulation's own state
  std::int32_t ai_at = 0;                  // +0x54: next run of the engineer's allocation (0x75d5e)
  bool entity = false;                     // +0x4c: the ship is in space combat (an entity)
  std::array<BarValue, 70> bars{};         // 0x161364
  std::int32_t life_warn = 100;            // 0x164bdc
  std::int32_t breach_at = 0;              // 0x210d40
  std::int32_t blink_at = 0;               // 0x210d48
  bool blink = false;                      // 0x210d44
  bool offline = false;                    // 0x210ae4: engineering offline
  bool shields_raised = false;             // 0x210d58
  bool game_over = false;                  // 0x210ae8 = 0x1fe / 0x210df8 = 1
  std::vector<VoiceRequest> voices;        // requests since the caller last emptied this
  std::array<std::int32_t, 0x84> voice_next{};  // 0x164c4c +0xc: when each voice may play again
};

// engineer/audio.cpp's voices (0x164c4c): channel (0..7 people, 8 and up sound effects), file, extra wait
struct EngineVoice { int channel; const char* file; int wait; };
const EngineVoice* engine_voice(int id);
// 0x75090: whether voice `id` plays now (its own wait over, its channel not busy); marks it played
bool take_voice(ShipSystems& s, int id, std::int32_t clock, bool channel_busy);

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
// 0x6f463(0): the sensors' strength, percent (units 8..12: unit 9 counts four times, the sum / 8)
int sensors(const ShipSystems& s);
// 0x43235: the fastest warp the engines allow, as 100 x warp (at most 0x3ac = 9.4)
int engine_limit(const ShipSystems& s);
// 0x70220: the bars from the units' values
void make_bars(ShipSystems& s);
// 0x727c6: one pass of the power and repair simulation (room = the current room, 0x167744)
void simulate(ShipSystems& s, std::int32_t clock, int room);
// 0x71968: the simulation's timers cleared (when engineering opens, through 0x70220)
void reset_timers(ShipSystems& s);
// 0x7a2cc: Geordi's allocation preset (levelN.dat, 35 words: each unit's order and limit); level 4 also
// raises the shields (0x7a560) the first time. Sets d5c.
void apply_level(ShipSystems& s, std::span<const std::uint8_t> level_dat, int level);
// Words of the original's ship record (+0x58 .. +0xbc the power block, +0xc0 .. +0xf4 the c0 block)
std::int32_t field(const ShipSystems& s, int at);
void set_field(ShipSystems& s, int at, std::int32_t v);
// The bars of unit u (power, repair)
int power_bar(int unit);
int repair_bar(int unit);

// 0x70173 (with 0x6ed42(0, 0x100e, 1)): every unit back to the table's values (general result 7000)
void repair_all(ShipSystems& s, std::int32_t clock);

}  // namespace afu::engineering
