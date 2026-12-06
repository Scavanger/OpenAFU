// SPDX-License-Identifier: GPL-3.0-or-later
// The power and repair simulation (engineer/gl.cpp 0x727c6 and the functions under it), run every
// pass on the bridge (0x616d9), in the astrogation computer (0x556ba), in engineering (0x6ad1a) and in
// space combat.
#include <algorithm>
#include <cstdlib>
#include <cstring>

#include "afu/engineering/systems.h"

namespace afu::engineering {
namespace {

constexpr int kPerm[8] = {0, 6, 1, 7, 2, 4, 5, 3};  // 0x164bac
// the game runs the FPU in truncation (0xb6dca); what fistp stores for a value out of range
int chop(long double v) { return (v >= -2147483648.0L && v < 2147483648.0L) ? int(v) : int(0x80000000u); }

struct Ship {
  ShipSystems& s;
  std::int32_t clock;
  int room;
  std::int32_t f(int at) const { return field(s, at); }
  void set(int at, std::int32_t v) { set_field(s, at, v); }
  void add(int at, std::int32_t v) { set(at, f(at) + v); }
  bool delegate() const { return s.delegate != 0; }
  void play(int id, bool flag) { s.voices.push_back({id, flag, false}); }   // 0x75090
  void queue(int id) { s.voices.push_back({id, false, true}); }            // 0x75383
  BarValue* pbar(std::size_t u) { return u < 35 ? &s.bars[std::size_t(power_bar(int(u)))] : nullptr; }
  BarValue* rbar(std::size_t u) { return u < 35 ? &s.bars[std::size_t(repair_bar(int(u)))] : nullptr; }
};

// 0x7435b: Geordi reports a reactor's state (which 0 matter/antimatter, 1 fusion)
void report(Ship& sh, int which, int pct, int eff) {
  const unsigned e = unsigned(eff);
  if (e < 9) {
    if (e < 3) {
      if (e == 1) {
        sh.play(0x6b, false);
        sh.queue(0x47);
        sh.queue(0x4e);
        sh.s.game_over = true;
      }
    } else if (e < 4) {
      sh.play(0x47, false);
      sh.queue(0x4d);
    } else if (4 < e && e < 7) {
      sh.play(0x6b, false);
      sh.queue(0x47);
      sh.queue(0x4c);
    }
  } else if (e < 0xc) {
    sh.play(0x6b, false);
    sh.queue(0x47);
    sh.queue(0x48);
  } else if (e < 0x13) {
    if (0xd < e && e < 0x11) {
      sh.play(0x6b, false);
      sh.queue(0x47);
      sh.queue(0x4b);
    }
  } else if (e < 0x16) {
    sh.play(0x6b, false);
    sh.queue(0x47);
    sh.queue(0x49);
  } else if (0x1c < e && e < 0x20) {
    sh.play(0x6b, false);
    sh.queue(0x47);
    if (which == 1) sh.queue(0x4a);
  }
  if (pct < 0x35 && 0x2f < pct) {
    sh.play(0x6b, true);
    sh.play(which == 1 ? 99 : 0x67, true);
  } else if (pct < 0x17 && 0x1b < pct) {  // (never true, as in the original)
    sh.play(0x6b, true);
    sh.play(which == 1 ? 100 : 0x68, true);
  } else if (pct < 0xe && 10 < pct) {
    sh.play(0x6b, true);
    sh.play(which == 1 ? 0x65 : 0x69, true);
  } else if (pct < 1) {
    sh.play(0x6b, true);
    sh.play(which == 1 ? 0x66 : 0x6a, true);
  }
}

// one reactor of 0x72df2: output word, last-run word, timer word, flag word, unit, factor, timer step
void reactor(Ship& sh, int out, int last, int timer, int flag, std::size_t unit, double factor, int which) {
  auto& s = sh.s;
  float t = float(sh.clock - sh.f(last));
  if (t <= 145.0f) {
    sh.set(out, 0);
    return;
  }
  t = float(double(t) / 291.3);
  if (1.0f < t) t = 1.0f;
  sh.set(last, sh.clock);
  Unit& u = s.units[unit];
  float level = float(u.i32(0x30)) / float(u.i32(0x38));
  const float eff = float(double(u.i32(0x78)) / 100.0);
  if (0.95 <= double(level)) level = float((double(level) - 0.95) * (which ? 16.0 : 8.0) + 1.0);
  sh.set(out, chop((long double)t * eff * level * (which ? 100.0L : 25.0L)));
  bool worse = false;
  if (level <= eff) {
    if (level * 2.0f < eff && 0x19 < sh.f(0x90) && sh.f(timer) < sh.clock) {
      u.set(0x78, std::min(u.i32(0x78) + 1, 0x5f));
      sh.set(timer, sh.clock + 0x110d);
    }
  } else if (sh.f(timer) < sh.clock) {
    if (sh.f(flag) == 100) {
      sh.set(flag, 99);
      sh.set(timer, sh.clock + 0x5af);
    } else {
      worse = true;
      u.set(0x78, std::max(u.i32(0x78) - 1, 0));
      if (which)
        sh.set(timer, sh.clock + 0x5af - chop((100.0L - u.i32(0x78)) * 10.0L));
      else
        sh.set(timer, sh.clock + 0x5af + (100 - u.i32(0x78)) * -4);
    }
  }
  const int pct = chop((long double)level * eff * 100.0L);
  if (worse && (u.i32(0x78) < 0x33 || pct < 0x36)) report(sh, which, pct, u.i32(0x78));
}

// 0x72df2: the reactors fill the power pool (+0x90) through the EPS grid
void reactors(Ship& sh) {
  auto& s = sh.s;
  if (s.units.size() < 35) return;
  reactor(sh, 0x5c, 0x64, 0x68, 0x6c, kWarpCore, 0, 0);
  reactor(sh, 0x78, 0x80, 0x84, 0x88, kFusionReactor, 0, 1);
  Unit& e = s.units[kEpsGrid];
  int cap = e.i32(0x38);
  if (e.i32(0x60) != 0)
    cap = chop((long double)e.i32(0x38) * (((long double)e.i32(0x70) - e.i32(0x60)) / (long double)e.i32(0x70)));
  sh.add(0x90, (sh.f(0x78) + sh.f(0x5c)) >> 1);
  sh.set(0x90, std::max(std::min(sh.f(0x90), cap), 0));
  if (e.i32(0x60) != 0 && e.i32(0x64) != 0 && sh.f(0x98) < sh.clock) {
    if (0 < sh.f(0x78) + sh.f(0x5c) || sh.f(0x90) != 0) {
      e.set(0x60, e.i32(0x60) - 1);
      e.set(0x64, e.i32(0x64) - 1);
    }
    sh.set(0x98, sh.clock + 0x123);
  }
  e.set(0x30, sh.f(0x90));
  BarValue* b = sh.pbar(kEpsGrid);
  b->level = chop((long double)e.i32(0x30) / (long double)e.i32(0x38) * 100.0L);
  if (0x61 < b->level) b->level = 100;
}

// the step of 0x7382e / 0x73afc / 0x73f02 moving the unit's charge (+0x34) toward its order (+0x98)
void follow_order(Unit& u) {
  if (u.i32(0x90) != 0) u.set(0x98, std::min(u.i32(0x98), u.i32(0x90)));
  if (u.i32(0x98) < u.i32(0x34))
    u.set(0x34, u.i32(0x34) - 1);
  else if (u.i32(0x34) < u.i32(0x98))
    u.set(0x34, u.i32(0x34) + 1);
  u.set(0x34, std::min(std::max(u.i32(0x34), 0), u.i32(0x38)));
}

// 0x73452: repairs
void repair(Ship& sh, Unit& u, std::size_t k) {
  if (sh.delegate() && u.i32(0x94) != u.i32(0x60)) {
    if (u.i32(0x94) < u.i32(0x64))
      u.set(0x64, u.i32(0x64) - 1);
    else if (u.i32(0x64) < u.i32(0x94))
      u.set(0x64, u.i32(0x64) + 1);
    u.set(0x64, std::min(std::max(u.i32(0x64), 0), u.i32(0x70)));
  }
  if (u.i32(0x60) < u.i32(0x64)) u.set(0x64, u.i32(0x60));
  if (u.i32(0x70) < u.i32(0x60)) u.set(0x60, u.i32(0x70));
  BarValue* rb = sh.rbar(k);
  if (sh.delegate()) {
    u.set(0x64, u.i32(0x60));
    if (rb) {
      rb->level = chop((long double)u.i32(0x60) / (long double)u.i32(0x70) * 100.0L);
      rb->marker = chop((long double)u.i32(0x64) / (long double)u.i32(0x70) * 100.0L);
    }
  }
  if (0 < u.i32(0x64) && u.i32(0x5c) < sh.clock && (0 < sh.f(0x90) || 0 < sh.f(0x5c) || 0 < sh.f(0x78))) {
    int n = chop((long double)(sh.clock - u.i32(0x5c)) / (long double)291.3f + 0.5L) + 1;
    if (4 < n) n = 5;
    u.set(0x64, std::max(u.i32(0x64) - n, 0));
    u.set(0x60, std::max(u.i32(0x60) - n, 0));
    if (sh.f(0x90) != 0)
      sh.add(0x90, -n);
    else if (sh.f(0x5c) != 0)
      sh.add(0x5c, -n);
    else if (sh.f(0x78) != 0)
      sh.add(0x78, -n);
    for (int at : {0x90, 0x5c, 0x78}) sh.set(at, std::max(sh.f(at), 0));
    if (u.i32(0x60) == 0)
      if (BarValue* pb = sh.pbar(k)) pb->marker = chop((long double)u.i32(0x34) / (long double)u.i32(0x38) * 100.0L);
    u.set(0x5c, sh.clock + 0x123);
  }
  if (rb) {
    rb->level = chop((long double)u.i32(0x60) / (long double)u.i32(0x70) * 100.0L);
    rb->marker = chop((long double)u.i32(0x64) / (long double)u.i32(0x70) * 100.0L);
  }
  sh.add(0xbc, u.i32(0x64));
  sh.add(0xb8, u.i32(0x64));
}

// 0x7382e: the torpedo launchers load torpedoes (25 power each)
void torpedoes(Ship& sh, Unit& u, std::size_t k) {
  BarValue* b = sh.pbar(k);
  if (0 < u.i32(0x60)) {
    if (b) *b = {};
    return;
  }
  if (sh.delegate() && u.i32(0x58) < sh.clock && u.i32(0x98) != u.i32(0x30)) follow_order(u);
  if (u.i32(0x30) < u.i32(0x34)) {
    if (0 < sh.f(0xa0) && u.i32(0x58) < sh.clock) {
      int from = 0;
      if (0x18 < sh.f(0x90))
        from = 0x90;
      else if (0x18 < sh.f(0x5c))
        from = 0x5c;
      else if (0x18 < sh.f(0x78))
        from = 0x78;
      if (from) {
        sh.add(0xa0, -1);
        sh.add(from, -0x19);
        u.set(0x30, u.i32(0x30) + 1);
        u.set(0x58, sh.clock + u.i32(0x40));
      }
    }
  } else if (u.i32(0x34) < u.i32(0x30) && u.i32(0x58) < sh.clock) {
    sh.add(0xa0, 1);
    sh.add(0x90, 0x14);
    u.set(0x30, u.i32(0x30) - 1);
    u.set(0x58, sh.clock + (u.i32(0x40) >> 1));
  }
  if (b) {
    b->level = chop((long double)u.i32(0x30) / (long double)u.i32(0x38) * 10.0L);
    if (sh.delegate()) b->marker = chop((long double)u.i32(0x34) / (long double)u.i32(0x38) * 10.0L);
  }
}

// 0x74703 / 0x74653: a bar value from a unit value, kept on the other value when within one step
int smooth(const Unit& u, int at, int other) {
  const int step = chop(1.0L / (long double)u.i32(0x38) * 100.0L);
  int v = chop((long double)u.i32(at) / (long double)u.i32(0x38) * 100.0L);
  const int d = other - v;
  if (d != 0 && std::abs(d) < step) v += d > 0 ? 1 : -1;
  return v;
}

// 0x73afc: the units drawing from the power pool
void consumer(Ship& sh, Unit& u, std::size_t k) {
  BarValue* b = sh.pbar(k);
  if (0 < u.i32(0x60)) {
    if (b) *b = {};
    return;
  }
  if (u.i32(0x4c) != 0 && (sh.room == 7 || sh.room == 9)) {  // a drain (combat)
    float t = float(double(float(sh.clock - u.i32(0x48))) / 291.3);
    if (1.0f <= t) t = 1.0f;
    t = float(u.i32(0x4c)) * t;
    if (1.0f <= t) {
      if (float(sh.f(0x90)) < t)
        u.set(0x30, std::max(u.i32(0x30) - chop(t), 0));
      else
        sh.add(0x90, -chop(t));
      u.set(0x48, sh.clock);
    }
  }
  if (sh.delegate() && u.i32(0x58) < sh.clock) {
    if (u.i32(0x98) != u.i32(0x30)) follow_order(u);
    if (b) b->marker = smooth(u, 0x34, b->level);
  }
  if (u.i32(0x30) < u.i32(0x34)) {
    if (0 < sh.f(0x90) && u.i32(0x58) < sh.clock) {
      int n = chop((long double)(sh.clock - u.i32(0x58)) / (long double)u.i32(0x40) + 0.5L) + 1;
      if (4 < n) n = 5;
      u.set(0x30, u.i32(0x30) + n);
      sh.add(0x90, -n);
      u.set(0x58, sh.clock + u.i32(0x40));
    }
  } else if (u.i32(0x34) < u.i32(0x30) && u.i32(0x58) < sh.clock) {
    Unit* eps = sh.s.units.size() > kEpsGrid ? &sh.s.units[kEpsGrid] : nullptr;  // power word 17
    if (!eps || eps->i32(0x60) == 0 || eps->i32(0x64) == 0) {
      sh.add(0x90, 1);
    } else {
      eps->set(0x60, eps->i32(0x60) - 1);
      eps->set(0x64, eps->i32(0x64) - 1);
      sh.set(0x98, sh.clock + 0x123);
    }
    u.set(0x30, u.i32(0x30) - 1);
    u.set(0x58, sh.clock + (u.i32(0x40) >> 1));
  }
  if (b) b->level = smooth(u, 0x30, b->marker);
  sh.add(0xb8, u.i32(0x34) - u.i32(0x30));
  sh.add(0xbc, u.i32(0x30));
}

// 0x73f02: the reactors' own output settings
void generator(Ship& sh, Unit& u, std::size_t k) {
  BarValue* b = sh.pbar(k);
  if (0 < u.i32(0x60)) {
    if (b) *b = {};
    return;
  }
  if (sh.delegate() && u.i32(0x58) < sh.clock && u.i32(0x98) != 0 && u.i32(0x98) != u.i32(0x30)) follow_order(u);
  if (u.i32(0x30) < u.i32(0x34)) {
    if (u.i32(0x58) < sh.clock && u.i32(0x30) < u.i32(0x38)) {
      int n = chop((long double)(sh.clock - u.i32(0x58)) / (long double)u.i32(0x40) + 0.5L) + 1;
      if (4 < n) n = 5;
      u.set(0x30, u.i32(0x30) + n);
      u.set(0x58, sh.clock + u.i32(0x40));
    }
  } else if (u.i32(0x34) < u.i32(0x30) && u.i32(0x58) < sh.clock) {
    u.set(0x30, u.i32(0x30) - 1);
    u.set(0x58, sh.clock + u.i32(0x40));
  }
  if (b) {
    b->level = chop((long double)u.i32(0x30) / (long double)u.i32(0x38) * 100.0L);
    if (sh.delegate()) b->marker = chop((long double)u.i32(0x34) / (long double)u.i32(0x38) * 100.0L);
  }
}

// 0x75d5e (outside combat, second argument 0): the reactors' orders from their output settings
void allocate(Ship& sh) {
  auto& s = sh.s;
  sh.set(0xec, chop((long double)sh.f(0xdc) / (long double)sh.f(0xe0) * 100.0L));
  sh.set(0xf0, chop((long double)sh.f(0xe4) / (long double)sh.f(0xe8) * 100.0L));
  if (s.units.size() < 35) return;
  Unit& core = s.units[kWarpCore];
  Unit& fusion = s.units[kFusionReactor];
  core.set(0x98, chop((long double)core.i32(0x38) * ((long double)sh.f(0x88) / 110.0L)));
  fusion.set(0x98, chop((long double)fusion.i32(0x38) * ((long double)sh.f(0x6c) / 110.0L)));
}

}  // namespace

namespace {
constexpr EngineVoice kVoices[0x83] = {{7, "cm_286.VAC", 0}, {7, "cm_282.VAC", 0}, {7, "cm_283.VAC", 0}, {7, "cm_284.VAC", 0}, {1, "FE0102D5.VAC", 0}, {0, "FE000294.VAC", 0}, {0, "FE00029D.VAC", 0}, {4, "FE04043F.VAC", 0}, {4, "FE040235.VAC", 0}, {6, "FE0602C7.VAC", 0}, {0, "FE00028C.VAC", 0}, {7, "FE090094.VAC", 0}, {7, "FE090055.VAC", 0}, {7, "FE090057.VAC", 0}, {0, "FE00027E.VAC", 0}, {0, "FE00027D.VAC", 0}, {4, "FE040256.VAC", 0}, {4, "FE04025B.VAC", 0}, {4, "FE04025A.VAC", 5820}, {6, "FE0602D1.VAC", 5820}, {7, "", 0}, {4, "FE04029A.VAC", 0}, {4, "FE04024F.VAC", 0}, {4, "FE040276.VAC", 0}, {4, "FE040261.VAC", 0}, {4, "FE040263.VAC", 0}, {4, "FE04027A.VAC", 17460}, {4, "FE040250.VAC", 0}, {4, "FE040241.VAC", 2910}, {6, "FE0602CB.VAC", 0}, {0, "FE000281.VAC", 0}, {4, "FE04024B.VAC", 5820}, {4, "FE040243.VAC", 0}, {4, "FE040258.VAC", 0}, {4, "FE040248.VAC", 5820}, {4, "FE040244.VAC", 0}, {4, "FE040245.VAC", 0}, {4, "FE04044A.VAC", 17460}, {4, "FE04024E.VAC", 0}, {4, "FE040259.VAC", 0}, {4, "FE04024F.VAC", 0}, {6, "FE0602D9.VAC", 0}, {6, "FE060204.VAC", 0}, {6, "FE060200.VAC", 0}, {6, "FE060205.VAC", 0}, {6, "FE060212.VAC", 0}, {4, "FE04022A.VAC", 5820}, {4, "FE040227.VAC", 0}, {4, "FE040222.VAC", 0}, {6, "FE0603CE.VAC", 5820}, {6, "FE0602DB.VAC", 0}, {6, "FE0602BA.VAC", 0}, {6, "FE0602C4.VAC", 0}, {6, "FE0602C3.VAC", 0}, {4, "FE040278.VAC", 0}, {4, "FE040279.VAC", 0}, {4, "FE04026D.VAC", 0}, {4, "FE040268.VAC", 0}, {4, "FE04026A.VAC", 0}, {4, "FE04026B.VAC", 0}, {4, "FE04026C.VAC", 0}, {4, "FE040269.VAC", 0}, {2, "FE0203BE.VAC", 0}, {2, "FE0203BF.VAC", 0}, {7, "cm_272.vac", 0}, {7, "cm_271.vac", 0}, {7, "cm_273.vac", 0}, {7, "cm_275.vac", 0}, {7, "cm_274.vac", 0}, {7, "cm_270.vac", 0}, {7, "cm_269.vac", 0}, {7, "FE090093.VAC", 0}, {7, "FE09001B.VAC", 0}, {7, "FE09001A.VAC", 0}, {7, "FE09001C.VAC", 0}, {7, "FE090023.VAC", 0}, {7, "FE090021.VAC", 0}, {7, "FE090022.VAC", 0}, {7, "FE090026.VAC", 0}, {4, "FE040273.VAC", 0}, {4, "FE04026E.VAC", 0}, {4, "FE040270.VAC", 0}, {4, "FE040272.VAC", 0}, {4, "", 0}, {4, "FE04026F.VAC", 0}, {7, "FE09002F.VAC", 0}, {7, "FE090048.VAC", 0}, {7, "FE090033.VAC", 0}, {7, "FE090032.VAC", 0}, {7, "FE090042.VAC", 0}, {4, "FE04019C.VAC", 0}, {4, "FE0402A8.VAC", 0}, {7, "cm_183.VAC", 5820}, {7, "cm_184.VAC", 5820}, {7, "cm_185.VAC", 5820}, {7, "cm_186.VAC", 5820}, {8, "shields.MAC", 0}, {8, "shieldd.MAC", 0}, {8, "redalert.MAC", 0}, {7, "cm_246.VAC", 2910}, {7, "cm_247.VAC", 2910}, {7, "cm_248.VAC", 2910}, {7, "cm_249.VAC", 2910}, {7, "cm_254.VAC", 2910}, {7, "cm_255.VAC", 2910}, {7, "cm_256.VAC", 2910}, {7, "cm_258.VAC", 2910}, {8, "breach.MAC", 0}, {9, "0_EXPLO.MAC", 0}, {10, "1_EXPLO.MAC", 0}, {8, "2_EXPLO.MAC", 0}, {8, "3_EXPLO.MAC", 0}, {8, "4_EXPLO.MAC", 0}, {0, "FE0001E6.VAC", 0}, {4, "FE040288.VAC", 174780}, {4, "FE040289.VAC", 174780}, {4, "FE04028A.VAC", 174780}, {4, "FE04028B.VAC", 174780}, {4, "FE04028C.VAC", 174780}, {2, "FE0202c1.VAC", 0}, {4, "FE04029f.VAC", 0}, {4, "FE040448.VAC", 0}, {4, "FE040279.VAC", 0}, {4, "FE040266.VAC", 0}, {6, "FE0602DD.VAC", 0}, {6, "FE0602DF.VAC", 0}, {4, "FE040265.VAC", 17460}, {4, "FE040267.VAC", 0}, {4, "FE040276.VAC", 0}, {7, "WARNINGC.MAC", 0}, {6, "FE0602C0.VAC", 0}};
}  // namespace

const EngineVoice* engine_voice(int id) { return id >= 0 && id < 0x83 && kVoices[id].file[0] ? &kVoices[id] : nullptr; }

bool take_voice(ShipSystems& s, int id, std::int32_t clock, bool busy) {
  if (id < 0 || id >= 0x84 || !engine_voice(id)) return false;
  if (s.voice_next[std::size_t(id)] > clock || busy) return false;
  s.voice_next[std::size_t(id)] = clock + 0x5af + kVoices[id].wait;
  return true;
}

std::int32_t field(const ShipSystems& s, int at) {
  std::int32_t v = 0;
  if (at >= 0x58 && at < 0xc0)
    std::memcpy(&v, &s.power[std::size_t(at - 0x58)], 4);
  else if (at >= 0xc0 && at < 0xf8)
    std::memcpy(&v, &s.c0[std::size_t(at - 0xc0)], 4);
  return v;
}
void set_field(ShipSystems& s, int at, std::int32_t v) {
  if (at >= 0x58 && at < 0xc0)
    std::memcpy(&s.power[std::size_t(at - 0x58)], &v, 4);
  else if (at >= 0xc0 && at < 0xf8)
    std::memcpy(&s.c0[std::size_t(at - 0xc0)], &v, 4);
}

int power_bar(int unit) {
  int k = unit;
  for (int j = 0; j < 8; ++j)
    if (kPerm[j] == unit) k = j;
  return 2 * k + 1;
}
int repair_bar(int unit) { return power_bar(unit) - 1; }

void make_bars(ShipSystems& s) {
  for (std::size_t k = 0; k < 35 && k < s.units.size(); ++k) {
    const std::size_t u = k < 8 ? std::size_t(kPerm[k]) : k;
    const Unit& x = s.units[u];
    const long double full = x.i32(0x38);
    BarValue& p = s.bars[2 * k + 1];
    BarValue& r = s.bars[2 * k];
    p.level = full != 0 ? chop((long double)x.i32(0x30) / full * 100.0L) : 0;
    p.marker = full != 0 ? chop((long double)x.i32(0x34) / full * 100.0L) : 0;
    r.marker = chop((long double)x.i32(0x64) / 180.0L * 100.0L);
    r.level = chop((long double)x.i32(0x60) / 180.0L * 100.0L);
  }
  reset_timers(s);  // 0x71968 (0x70a96 before it makes the original's unit lists)
}

void reset_timers(ShipSystems& s) {
  for (Unit& u : s.units) {
    u.set(0x58, 0);
    u.set(0x5c, 0);
  }
  s.ai_at = 0;
  for (int at : {0x64, 0x68, 0x80, 0x84, 0x98}) set_field(s, at, 0);
}

void apply_level(ShipSystems& s, std::span<const std::uint8_t> dat, int level) {
  if (level < 0 || level >= 5) return;
  for (std::size_t k = 0; k < s.units.size() && (k + 1) * 4 <= dat.size(); ++k) {
    std::int32_t v;
    std::memcpy(&v, &dat[k * 4], 4);
    s.units[k].set(0x98, v);
    s.units[k].set(0x90, v);
  }
  if (level == 4 && s.d61 == 0) {  // 0x7a560 ("Shields raised to 100%")
    for (std::size_t k = 0; k < s.units.size(); ++k) {
      Unit& u = s.units[k];
      if (u.i32(0x20) != kShield || u.i32(0x60) != 0) continue;
      if (!s.shields_raised) u.set(0x30, u.i32(0x38));
      u.set(0x34, u.i32(0x38));
      u.set(0x98, u.i32(0x38));
      u.set(0x90, 0);
      s.bars[std::size_t(power_bar(int(k)))].marker = 100;
    }
    s.d61 = 1;
    s.shields_raised = true;
  }
  s.d5c = level;
}

void simulate(ShipSystems& s, std::int32_t clock, int room) {
  Ship sh{s, clock, room};
  if (std::abs(s.blink_at - clock) > 0x110d) s.blink_at = clock;
  if (s.offline && room == 9) {
    if (s.blink_at < clock) {
      s.blink = !s.blink;
      s.blink_at = clock + 0x48;
    }
    sh.set(0xb8, 0);
    for (const Unit& u : s.units) {
      const auto t = unsigned(u.i32(0x20));
      if (t == 2 || t == 5 || t == 6 || t == 0xd) continue;
      sh.add(0xb8, u.i32(0x34) - u.i32(0x30));
    }
    return;
  }
  reactors(sh);
  sh.set(0xbc, 0);
  sh.set(0xb8, 0);
  if (s.ai_at < clock) {
    allocate(sh);  // (0x75adc in combat with the engineer delegated)
    s.ai_at = clock + 0x5af;
  } else if (std::abs(s.ai_at - clock) > 0x110d) {
    s.ai_at = clock;
  }
  for (int at : {0xe0, 0xdc, 0xe8, 0xe4}) sh.set(at, 0);
  for (std::size_t k = 0; k < s.units.size(); ++k) {
    Unit& u = s.units[k];
    const auto t = unsigned(u.i32(0x20));
    sh.add(0xe0, u.i32(0x70));
    sh.add(0xdc, u.i32(0x60));
    if (t == 5 || t == 6) {
      generator(sh, u, k);
    } else {
      sh.add(0xe8, u.i32(0x38));
      sh.add(0xe4, u.i32(0x30));
      if (t == 2)
        torpedoes(sh, u, k);
      else if (t != 0xd)
        consumer(sh, u, k);
    }
    repair(sh, u, k);
  }
  // life support: Geordi's warnings, and the end when it fails
  if (s.units.size() > 23) {
    const Unit& life = s.units[23];
    const int pct = chop((long double)life.i32(0x30) / (long double)life.i32(0x38) * 100.0L);
    if (pct <= s.life_warn) {
      s.life_warn = pct;
      if (0x31 <= pct && pct <= 0x33) {
        sh.play(0x6b, false);
        sh.queue(0x5c);
      } else if (0x18 <= pct && pct <= 0x1a) {
        sh.play(0x6b, false);
        sh.queue(0x5d);
      } else if (0 < pct && pct < 3) {
        sh.play(0x6b, false);
        sh.queue(0x5e);
      }
      if (life.i32(0x30) < 1) {
        if (s.breach_at == 0) {
          s.breach_at = clock + 0x16bc;
          sh.play(0x6b, false);
          sh.queue(0x5f);
        } else {
          sh.play(0x6b, false);
          if (s.breach_at < clock) s.game_over = true;
        }
      } else {
        s.breach_at = 0;
      }
    }
  }
}

}  // namespace afu::engineering
