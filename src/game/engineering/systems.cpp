// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/engineering/systems.h"

#include <cstring>

namespace afu::engineering {
namespace {
#include "eng_tables.inc"

struct Reader {
  std::span<const std::uint8_t> d;
  std::size_t at = 0;
  bool ok = true;
  void read(void* out, std::size_t n) {
    if (!ok || at + n > d.size()) { ok = false; return; }
    std::memcpy(out, d.data() + at, n);
    at += n;
  }
  std::int32_t i32() { std::int32_t v = 0; read(&v, 4); return v; }
  std::uint8_t u8() { std::uint8_t v = 0; read(&v, 1); return v; }
};

void put(std::vector<std::uint8_t>& b, const void* p, std::size_t n) {
  const auto* c = static_cast<const std::uint8_t*>(p);
  b.insert(b.end(), c, c + n);
}
void put32(std::vector<std::uint8_t>& b, std::int32_t v) { put(b, &v, 4); }

std::int32_t w(const std::array<std::uint8_t, 0x68>& p, int k) { std::int32_t v; std::memcpy(&v, &p[std::size_t(k) * 4], 4); return v; }
void setw(std::array<std::uint8_t, 0x68>& p, int k, std::int32_t v) { std::memcpy(&p[std::size_t(k) * 4], &v, 4); }

// 0x71eb4: the power block (words 6, 13 and 17 are pointers to units 0x21, 0x22, 0x20 in the original)
void init_power(ShipSystems& s, std::int32_t clock) {
  for (Unit& u : s.units) {
    u.set(0x4c, 0);
    u.set(0x48, 0);
  }
  auto& p = s.power;
  const std::int32_t keep6 = w(p, 6), keep13 = w(p, 13), keep17 = w(p, 17);
  setw(p, 0, 0xffff); setw(p, 1, 0x14); setw(p, 2, 0x123); setw(p, 3, clock); setw(p, 4, clock); setw(p, 5, 100);
  setw(p, 6, keep6);
  setw(p, 7, 0xffff); setw(p, 8, 0x4b); setw(p, 9, 0x123); setw(p, 10, clock); setw(p, 11, clock); setw(p, 12, 100);
  setw(p, 13, keep13);
  setw(p, 14, 0x960); setw(p, 15, 0x123); setw(p, 16, clock);
  setw(p, 17, keep17);
  setw(p, 18, 0x113); setw(p, 19, 0); setw(p, 20, 2); setw(p, 24, 0); setw(p, 25, 0);
}

int round_chop(double v) { return int(v); }  // the game sets truncation (0xb6dca)
}  // namespace

std::string Unit::name() const {
  std::string n;
  for (std::size_t k = 0; k < 0x20 && m[k]; ++k) n += char(m[k]);
  return n;
}
std::int32_t Unit::i32(std::size_t at) const { std::int32_t v; std::memcpy(&v, &m[at], 4); return v; }
void Unit::set(std::size_t at, std::int32_t v) { std::memcpy(&m[at], &v, 4); }

ShipSystems new_ship(std::int32_t clock) {
  ShipSystems s;
  s.units.resize(35);
  for (int k = 0; k < 35; ++k) std::memcpy(s.units[std::size_t(k)].m.data(), kDefaultUnits[k], 0x9c);
  const char* n = "Enterprise";
  std::memcpy(s.name.data(), n, std::strlen(n));
  init_power(s, clock);
  make_bars(s);
  return s;
}

std::optional<ShipSystems> parse_space_block(std::span<const std::uint8_t> block, std::int32_t clock) {
  Reader r{block};
  if (r.i32() != 0x08080808) return std::nullopt;
  ShipSystems s = new_ship(clock);
  s.dc0 = r.i32();
  s.encounter = r.i32();
  const std::int32_t mark = r.i32();
  if (mark == 0x0a0a0a0a) {
    r.read(s.name.data(), 0x1e);
    const std::int32_t count = r.i32();
    s.kind = r.i32();
    r.read(s.power.data(), 0x68);
    r.read(s.c0.data(), 0x38);
    if (count < 0 || count > 64) return std::nullopt;
    s.units.resize(std::size_t(count));
    for (Unit& u : s.units) {
      u.set(0x30, r.i32());
      u.set(0x34, r.i32());
      r.i32();  // +0x38, +0x3c: not taken back
      r.i32();
      u.set(0x4c, r.i32());
      u.set(0x48, 0);
      u.set(0x58, 0);
      u.set(0x5c, 0);
      u.set(0x60, r.i32());
      u.set(0x64, r.i32());
      if (u.i32(0x60) != 0) u.set(0x30, 0);
      for (int k = 0; k < 4; ++k) r.i32();  // +0x68 +0x6c +0x70 +0x84: not taken back
      u.set(0x90, r.i32());
      u.set(0x98, r.i32());
      u.set(0x94, r.i32());
      for (int k = 0; k < 4; ++k) r.i32();  // the two bars' values (made again from the unit)
    }
    if (r.i32() != std::int32_t(0xa0a0a0a0)) return std::nullopt;
    if (r.i32() != 0x0b0b0b0b) return std::nullopt;
  } else {
    s.has_ship = true;  // the original makes a new Enterprise
    if (mark != 0x0b0b0b0b) return std::nullopt;
  }
  s.d60 = r.u8();
  s.e94 = r.i32();
  s.d61 = r.u8();
  s.saved_delegate = r.u8();  // read and dropped: the delegate setting follows the difficulty (0x6abeb)
  s.a4_75 = r.u8();           // read and dropped
  s.a4_74 = r.u8();           // read into 0x1896a4 +0x1d
  s.d5c = r.i32();
  if (!r.ok || r.i32() != std::int32_t(0xb0b0b0b0)) return std::nullopt;
  make_bars(s);  // 0x70220
  return s;
}

std::vector<std::uint8_t> space_block(const ShipSystems& in) {
  ShipSystems s = in;
  std::vector<std::uint8_t> b;
  put32(b, 0x08080808);
  put32(b, s.dc0);
  put32(b, s.encounter);
  if (s.has_ship) {
    // (0x70220 / 0x71968 run before this in the original; what they clear is already clear in a loaded
    // game, and a new game's block keeps its values: written as held)
    put32(b, 0x0a0a0a0a);
    put(b, s.name.data(), 0x1e);
    put32(b, std::int32_t(s.units.size()));
    put32(b, s.kind);
    put(b, s.power.data(), 0x68);
    put(b, s.c0.data(), 0x38);
    // 0x70220: the bars of unit k (k < 8 through table 0x164bac) from its values
    static constexpr int kShieldOrder[8] = {0, 6, 1, 7, 2, 4, 5, 3};
    std::vector<std::array<std::int32_t, 4>> bars(s.units.size(), {-1, -1, -1, -1});
    for (std::size_t k = 0; k < s.units.size(); ++k) {
      const std::size_t u = k < 8 ? std::size_t(kShieldOrder[k]) : k;
      if (u >= s.units.size()) continue;
      const Unit& x = s.units[u];
      const double full = x.i32(0x38);
      bars[u] = {full ? round_chop(double(x.i32(0x34)) / full * 100.0) : 0, full ? round_chop(double(x.i32(0x30)) / full * 100.0) : 0,
                 round_chop(double(x.i32(0x64)) / 180.0 * 100.0), round_chop(double(x.i32(0x60)) / 180.0 * 100.0)};
    }
    for (std::size_t k = 0; k < s.units.size(); ++k) {
      const Unit& u = s.units[k];
      for (std::size_t at : {0x30, 0x34, 0x38, 0x3c, 0x4c, 0x60, 0x64, 0x68, 0x6c, 0x70, 0x84, 0x90, 0x98, 0x94}) put32(b, u.i32(at));
      for (std::int32_t v : bars[k]) put32(b, v);
    }
    put32(b, std::int32_t(0xa0a0a0a0));
  }
  put32(b, 0x0b0b0b0b);
  b.push_back(s.d60);
  put32(b, s.e94);
  b.push_back(s.d61);
  b.push_back(s.delegate);
  b.push_back(s.a4_75);
  b.push_back(s.a4_74);
  put32(b, s.d5c);
  put32(b, std::int32_t(0xb0b0b0b0));
  put32(b, std::int32_t(0x80808080));
  return b;
}

int unit_percent(const Unit& u) {
  const std::int32_t full = u.i32(0x38);
  if (full == 0) return 0;
  return int((long double)u.i32(0x30) / (long double)full * 100.0L);
}

int overall(const ShipSystems& s) {
  if (s.units.size() < 35) return 100;
  auto p = [&](int k) { return unit_percent(s.units[std::size_t(k)]); };
  int core = p(kWarpCore);
  core = core + (core >> 2) + (core >> 3);
  const int port = p(kPortWarp), stb = p(kStarboardWarp);
  int fusion = p(kFusionReactor);
  fusion = fusion + (fusion >> 3) + (fusion >> 2);
  const int main_imp = p(kMainImpulse), port_imp = p(kPortImpulse), stb_imp = p(kStarboardImpulse);
  int warp = ((port + stb) >> 1) * core / 100;
  if (warp > 99) warp = 100;
  if (warp == 0) return 0;
  const int imp = std::max(stb_imp, std::max(port_imp, main_imp));
  int impulse = imp * fusion / 100;
  if (impulse > 99) impulse = 100;
  return ((impulse >> 1) + warp * 3 + (warp >> 1)) >> 2;
}

int computer_cores(const ShipSystems& s) {
  if (s.units.size() < 35) return 100;
  return std::max(unit_percent(s.units[kComputerCore1]), std::max(unit_percent(s.units[kComputerCore2]), unit_percent(s.units[kComputerCore3])));
}

int sensors(const ShipSystems& s) {
  if (s.units.size() < 35) return 100;
  return (unit_percent(s.units[9]) * 4 + unit_percent(s.units[8]) + unit_percent(s.units[10]) +
          unit_percent(s.units[11]) + unit_percent(s.units[12])) >> 3;
}

int engine_limit(const ShipSystems& s) {
  const int v = overall(s) * 10 + 100;
  int limit = v - v % 10;
  if (limit > 0x3ac || limit < 0) limit = 0x3ac;
  return limit;
}

void repair_all(ShipSystems& s, std::int32_t clock) {
  const std::size_t n = std::min<std::size_t>(s.units.size(), 35);
  for (std::size_t k = 0; k < n; ++k) std::memcpy(s.units[k].m.data(), kDefaultUnits[k], 0x9c);
  for (Unit& u : s.units) {  // 0x71968
    u.set(0x58, 0);
    u.set(0x5c, 0);
  }
  init_power(s, clock);  // 0x71eb4
}

}  // namespace afu::engineering
