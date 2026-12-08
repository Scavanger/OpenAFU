// SPDX-License-Identifier: GPL-3.0-or-later
// A battle's arena made from nothing: the program STTNG.OVL as loaded (its globals at their places),
// then what the original's start-up and its rooms before combat left in memory that combat reads:
// the screen library's tables and fonts, the palette, the engineering panel, the combat record P,
// the Enterprise's engineering record and units, the world record, and the game's settings. The
// engine around combat keeps what lasts from battle to battle (CombatState) and gets it back after.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "afu/engineering/systems.h"
#include "afu/space/host.h"

namespace afu::space {

struct CombatState {
  engineering::ShipSystems* ship = nullptr;  // the Enterprise (required)
  int difficulty = 0;                        // 0x18955c
  int combat_difficulty = -1;                // 0x16642c: the difficulty combat last set P +0x75 from (-1 none yet)
  bool auto_weapons = false;                 // P +0x75 (as combat last left it; set from the difficulty the first time)
  bool sound_on = true, music_on = true;     // 0x189558, 0x189559
  int effects_volume = 0x7fff, music_volume = 0x7fff;  // 0x102ac4, 0x102ac0
  std::uint32_t clock = 0;                   // the game clock (0x159554, 0x123 a second)
  std::vector<std::uint8_t> astro;           // the ship's travel record (0x210764; the astro save block)
  int warp_films = 1;                        // 0x159ebc: how many warp films the game shows
  // out: an autowarp combat left on (exit 0x104): 0x210350, its speed 0x210354, its place 0x210344
  bool autowarp = false;
  std::int32_t autowarp_speed = 0;
  std::array<std::int16_t, 5> autowarp_place{};
  // out: *(world + 0xc)->id, the encounter's Exit or Warp script object to execute on return to the bridge (0x1319a)
  std::int32_t exit_object = -1;
};

// The stack pointer combat starts with (as the original's room loop called room 7).
constexpr std::uint32_t kCombatEsp = 0x82620a4;

// Fills `m` (empty) for a battle; `host` is the CombatHost over `m` (files, the heap). `program` is
// STTNG.OVL. Throws std::runtime_error when the program or a file it needs is missing.
void build_arena(ArenaMem& m, CombatHost& host, const std::vector<std::uint8_t>& program, const CombatState& state);

// After the battle: what lasts (the Enterprise's record and units, the settings combat changes) back
// into `state`.
void read_back(ArenaMem& m, CombatState& state);

// The Enterprise's record, units and state between the arena and the engine (when combat hands
// over to the engineering room and takes it back).
void write_ship(ArenaMem& m, Fallback& fallback, const engineering::ShipSystems& ship);
void read_ship(ArenaMem& m, engineering::ShipSystems& ship);

// The world record's fields the arena owns (pointers): left out when copying it either way.
bool world_pointer_field(std::size_t at);

}  // namespace afu::space
