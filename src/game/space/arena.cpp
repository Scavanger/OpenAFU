// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/arena.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <string>

#include "afu/language.h"
#include "afu/le_image.h"
#include "afu/space/program.h"
#include "afu/space/setup.h"

namespace afu::space {

namespace {

constexpr std::uint32_t kShift = 0x7ff0000;

std::uint32_t put_string(ArenaMem& m, CombatHost& host, const std::string& s) {
  const std::uint32_t p = host.alloc(std::uint32_t(s.size() + 1));
  m.write(p, s.c_str(), s.size() + 1);
  return p;
}

// Unit fields the arena owns: pointers into the bar table (0x70220 / 0x6f0e4 set them).
bool unit_pointer_field(std::size_t at) { return at >= 0x88 && at < 0x90; }

// The engineering record's power block (+0x58): words 6, 13 and 17 point at units.
bool power_pointer_field(std::size_t at) {
  const std::size_t w = at / 4;
  return w == 6 || w == 13 || w == 17;
}

}  // namespace

bool world_pointer_field(std::size_t at) {
  return (at >= 0xc && at < 0x10) || (at >= 0xd0 && at < 0xd4);  // +0xc the enemy's record, +0xd0 the encounter table
}

void write_ship(ArenaMem& m, Fallback& fallback, const engineering::ShipSystems& ship) {
  const std::uint32_t E = m.r32(m.g(0x1896a8));
  m.fill(E, 0, 0x1e);
  m.write(E, ship.name.data(), ship.name.size());
  const std::uint32_t count = std::uint32_t(std::min<std::size_t>(ship.units.size(), 35));
  const std::uint32_t units = m.r32(E + 0x20);
  for (std::uint32_t k = 0; k < count; ++k)
    for (std::size_t at = 0; at < 0x9c; ++at)
      if (!unit_pointer_field(at)) m.w8(units + k * 0x9c + std::uint32_t(at), ship.units[k].m[at]);
  m.w32(E + 0x24, count);
  m.w32(E + 0x50, std::uint32_t(ship.kind));
  m.w32(E + 0x54, std::uint32_t(ship.ai_at));
  for (std::size_t at = 0; at < 0x68; ++at)
    if (!power_pointer_field(at)) m.w8(E + 0x58 + std::uint32_t(at), ship.power[at]);
  m.write(E + 0xc0, ship.c0.data(), ship.c0.size());
  engineering_readouts(m, fallback, E);  // the units' bar pointers (0x6f0e4)
  for (std::uint32_t k = 0; k < 70; ++k) {
    m.w32(m.g(0x161364) + k * 0x30, std::uint32_t(ship.bars[k].marker));
    m.w32(m.g(0x161364) + k * 0x30 + 4, std::uint32_t(ship.bars[k].level));
  }
  m.w8(m.r32(m.g(0x1896a0)) + 0xac, ship.delegate);
  // The ship's other state (saved with it, or the simulation's own).
  m.w32(m.g(0x210dc0), std::uint32_t(ship.dc0));
  m.w32(m.g(0x167f8c), std::uint32_t(ship.encounter));
  m.w8(m.g(0x210d60), ship.d60);
  m.w8(m.g(0x210d61), ship.d61);
  m.w32(m.g(0x210e94), std::uint32_t(ship.e94));
  m.w32(m.g(0x210d5c), std::uint32_t(ship.d5c));
  m.w32(m.g(0x164bdc), std::uint32_t(ship.life_warn));
  m.w32(m.g(0x210d40), std::uint32_t(ship.breach_at));
  m.w32(m.g(0x210d48), std::uint32_t(ship.blink_at));
  m.w8(m.g(0x210d44), ship.blink ? 1 : 0);
  m.w8(m.g(0x210ae4), ship.offline ? 1 : 0);
  m.w8(m.g(0x210d58), ship.shields_raised ? 1 : 0);
  for (std::uint32_t k = 0; k < ship.voice_next.size(); ++k)
    m.w32(m.g(0x164c4c) + k * 0x14 + 0xc, std::uint32_t(ship.voice_next[k]));
}

void build_arena(ArenaMem& m, CombatHost& host, const std::vector<std::uint8_t>& program, const CombatState& st) {
  if (!st.ship) throw std::runtime_error("combat: no ship");
  engineering::ShipSystems& ship = *st.ship;
  m.shift = kShift;

  // The program as loaded (the original's own globals, with their first values), in 1.01a's layout
  // whatever the release (program.h).
  const CombatProgram loaded = combat_program(program, kShift);
  for (const LeObject& ob : loaded.image.objects) {
    m.map(ob.base, ob.size);
    m.write(ob.base, ob.bytes.data(), ob.bytes.size());
  }

  m.literals.clear();
  m.fonts.clear();
  for (const auto& literal : loaded.literals)
    m.literals.emplace(literal.original, put_string(m, host, literal.text));
  for (const auto& text : loaded.pointed) m.w32(m.g(text.original), put_string(m, host, text.text));

  // The settings (0x13b6e from the options file).
  m.w32(m.g(0x18955c), std::uint32_t(st.difficulty));
  m.w8(m.g(0x189558), st.sound_on ? 1 : 0);
  m.w8(m.g(0x189559), st.music_on ? 1 : 0);
  m.w32(m.g(0x102ac4), std::uint32_t(st.effects_volume));
  m.w32(m.g(0x102ac0), std::uint32_t(st.music_volume));
  m.write(m.g(0x189560), ".\\", 3);  // the game's folder (file names are built on it)
  m.w32(m.g(0x159554), st.clock);

  // The screen library (0x34240 / 0x353fc): a 640×480 back buffer at 0x105350, its row table and the
  // rows to show (all, at first), the sprites' clear colour (0x330a9(0xd), 0x14027).
  m.w32(m.g(0x105340), 640);
  m.w32(m.g(0x105344), 480);
  for (std::uint32_t y = 0; y < 480; ++y) {
    m.w32(m.g(0x150350) + 4 * y, m.g(0x105350) + 640 * y);
    m.w16(m.g(0x151380) + 2 * y, 0xffff);
  }
  m.w8(m.g(0x1041b0), 0x0d);

  // The fonts FONT0.FON .. FONT9.FON (0x1673e), font 0 current.
  for (std::uint32_t k = 0; k < 10; ++k) {
    const std::string file = "FONT" + std::to_string(k) + ".FON";
    const std::uint32_t name = put_string(m, host, file);
    m.w32(m.g(0x1052fc) + 4 * k, host.call(0x2160c, {name, 0}));
    if (language::pack.messages.empty() || m.r32(m.g(0x1052fc) + 4 * k) == 0) continue;
    if (const auto bytes = host.game_file(file))
      if (auto font = language::font(*bytes)) m.fonts[m.r32(m.g(0x1052fc) + 4 * k)] = std::move(*font);
  }
  if (m.r32(m.g(0x1052fc)) == 0) throw std::runtime_error("combat: FONT0.FON is missing");
  m.w32(m.g(0x1052f8), m.r32(m.g(0x1052fc)));

  // The palette's upper half from STANDARD.PAL (0x14910), then marked as loaded and shown.
  m.w32(m.g(0x1896b0), 0);
  host.call(0x14910, {});
  m.w8(m.g(0x1896c4), 1);

  // The engineering panel (0x6a934): +0 1, +0xac Geordi runs engineering.
  const std::uint32_t panel = host.alloc(0xcc);
  m.w8(panel, 1);
  m.w8(panel + 0xac, ship.delegate);
  m.w32(m.g(0x1896a0), panel);

  // The combat record P (0x8117b).
  const std::uint32_t P = host.alloc(0xac);
  m.w32(P, 1);
  m.w8(P + 0xa8, 0xcf);
  m.w8(P + 0x75, st.combat_difficulty < 0 ? (st.difficulty < 1 ? 1 : 0) : (st.auto_weapons ? 1 : 0));
  m.w8(P + 0x74, ship.a4_74);
  if (st.combat_difficulty >= 0) m.w32(m.g(0x16642c), std::uint32_t(st.combat_difficulty));  // (else as loaded: -1)
  m.w32(m.g(0x1896a4), P);

  // The Enterprise's engineering record (0x70513(0)) with the engine's values.
  const std::uint32_t E = make_engineering(m, host, 0);
  m.w32(m.g(0x1896a8), E);
  write_ship(m, host, ship);

  // The ship's travel record (0x210764), the warp films shown (0x159ebc).
  if (!st.astro.empty()) {
    const std::uint32_t astro = host.alloc(std::uint32_t(std::max<std::size_t>(st.astro.size(), 0x300)));
    m.write(astro, st.astro.data(), st.astro.size());
    m.w32(m.g(0x210764), astro);
  }
  m.w8(m.g(0x159ebc), std::uint8_t(st.warp_films));

  // The world record (0xaaa9c); its values come from the engine before every script call.
  const std::uint32_t world = host.alloc(0xec);
  m.w32(world + 0xbc, 0);
  for (std::uint32_t at : {0xc0u, 0xc4u, 0xc8u, 0xccu, 0x64u, 0x68u, 0x6cu, 0x70u, 0x1cu, 0x4u}) m.w32(world + at, 0xffffffff);
  m.w8(world + 0x60, 0xff);
  m.w32(m.g(0x2115b8), world);
  host.sync_objects(true);
}

void read_ship(ArenaMem& m, engineering::ShipSystems& ship) {
  const std::uint32_t E = m.r32(m.g(0x1896a8));
  const std::uint32_t units = m.r32(E + 0x20);
  const std::uint32_t count = std::uint32_t(std::min<std::size_t>(ship.units.size(), m.r32(E + 0x24)));
  for (std::uint32_t k = 0; k < count; ++k)
    for (std::size_t at = 0; at < 0x9c; ++at)
      if (!unit_pointer_field(at)) ship.units[k].m[at] = m.r8(units + k * 0x9c + std::uint32_t(at));
  ship.kind = std::int32_t(m.r32(E + 0x50));
  ship.ai_at = std::int32_t(m.r32(E + 0x54));
  for (std::size_t at = 0; at < 0x68; ++at)
    if (!power_pointer_field(at)) ship.power[at] = m.r8(E + 0x58 + std::uint32_t(at));
  m.read(E + 0xc0, ship.c0.data(), ship.c0.size());
  for (std::uint32_t k = 0; k < 70; ++k) {
    ship.bars[k].marker = std::int32_t(m.r32(m.g(0x161364) + k * 0x30));
    ship.bars[k].level = std::int32_t(m.r32(m.g(0x161364) + k * 0x30 + 4));
  }
  ship.delegate = m.r8(m.r32(m.g(0x1896a0)) + 0xac);
  ship.a4_74 = m.r8(m.r32(m.g(0x1896a4)) + 0x74);
  ship.dc0 = std::int32_t(m.r32(m.g(0x210dc0)));
  ship.encounter = std::int32_t(m.r32(m.g(0x167f8c)));
  ship.d60 = m.r8(m.g(0x210d60));
  ship.d61 = m.r8(m.g(0x210d61));
  ship.e94 = std::int32_t(m.r32(m.g(0x210e94)));
  ship.d5c = std::int32_t(m.r32(m.g(0x210d5c)));
  ship.life_warn = std::int32_t(m.r32(m.g(0x164bdc)));
  ship.breach_at = std::int32_t(m.r32(m.g(0x210d40)));
  ship.blink_at = std::int32_t(m.r32(m.g(0x210d48)));
  ship.blink = m.r8(m.g(0x210d44)) != 0;
  ship.offline = m.r8(m.g(0x210ae4)) != 0;
  ship.shields_raised = m.r8(m.g(0x210d58)) != 0;
  ship.game_over = m.r32(m.g(0x210df8)) != 0 && m.r32(m.g(0x210ae8)) == 0x1fe;
  for (std::uint32_t k = 0; k < ship.voice_next.size(); ++k)
    ship.voice_next[k] = std::int32_t(m.r32(m.g(0x164c4c) + k * 0x14 + 0xc));
}

void read_back(ArenaMem& m, CombatState& st) {
  read_ship(m, *st.ship);
  st.auto_weapons = m.r8(m.r32(m.g(0x1896a4)) + 0x75) != 0;
  st.combat_difficulty = std::int32_t(m.r32(m.g(0x16642c)));
  st.clock = m.r32(m.g(0x159554));
  st.autowarp = m.r32(m.g(0x210350)) != 0;
  st.autowarp_speed = std::int32_t(m.r32(m.g(0x210354)));
  for (std::uint32_t j = 0; j < 5; ++j) st.autowarp_place[j] = std::int16_t(m.r16(m.g(0x210344) + 2 * j));
  const std::uint32_t world = m.r32(m.g(0x2115b8));
  const std::uint32_t exit_ptr = world ? m.r32(world + 0xc) : 0;
  st.exit_object = exit_ptr ? std::int32_t(m.r32(exit_ptr)) : -1;
}

}  // namespace afu::space
