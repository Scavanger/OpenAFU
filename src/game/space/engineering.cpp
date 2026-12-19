// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/engineering.h"
#include "afu/space/sound.h"
#include "afu/space/gfx.h"

#include "afu/space/ai.h"
#include "afu/space/math3d.h"
#include "afu/space/stars.h"

namespace afu::space {

namespace {
std::int32_t ri(Mem& m, std::uint32_t a) { return std::int32_t(m.r32(a)); }
void wi(Mem& m, std::uint32_t a, std::int32_t v) { m.w32(a, std::uint32_t(v)); }
// fild a; fild b; fdivp; fmul k; chop: a / b · k as an integer.
std::int32_t percent(Mem& m, std::uint32_t a, std::uint32_t b, std::uint32_t k) {
  return truncate_to_int(double(ri(m, a)) / double(ri(m, b)) * m.rd(m.g(k)));
}
std::int32_t not_below_zero(std::int32_t v) { return v > 0 ? v : 0; }
}  // namespace

void system_power(Mem& m, std::uint32_t record, std::uint32_t s) {
  const std::uint32_t e = record + 0x58;
  const std::uint32_t gauge = m.r32(s + 0x8c);
  const std::uint32_t flag = m.r32(s + 0x88);
  const bool players = record == m.r32(m.g(0x1896a8));
  const bool manual = m.r8(m.r32(m.g(0x1896a0)) + 0xac) != 0;
  if ((!players || manual) && ri(m, s + 0x94) != ri(m, s + 0x60)) {
    if (ri(m, s + 0x64) > ri(m, s + 0x94)) wi(m, s + 0x64, ri(m, s + 0x64) - 1);
    else if (ri(m, s + 0x64) < ri(m, s + 0x94)) wi(m, s + 0x64, ri(m, s + 0x64) + 1);
    wi(m, s + 0x64, not_below_zero(ri(m, s + 0x64)));
    wi(m, s + 0x64, ri(m, s + 0x64) < ri(m, s + 0x70) ? ri(m, s + 0x64) : ri(m, s + 0x70));
  }
  if (ri(m, s + 0x64) > ri(m, s + 0x60)) wi(m, s + 0x64, ri(m, s + 0x60));
  if (ri(m, s + 0x60) > ri(m, s + 0x70)) wi(m, s + 0x60, ri(m, s + 0x70));
  if (players) {
    if (manual) {
      wi(m, s + 0x64, ri(m, s + 0x60));
      if (gauge != 0) {
        wi(m, gauge + 4, percent(m, s + 0x60, s + 0x70, 0xf85f1));
        wi(m, gauge, percent(m, s + 0x64, s + 0x70, 0xf85f1));
      }
    }
  } else {
    wi(m, s + 0x64, ri(m, s + 0x60));
  }
  if (ri(m, s + 0x64) > 0 && ri(m, m.g(0x159554)) > ri(m, s + 0x5c) &&
      (ri(m, e + 0x38) > 0 || ri(m, e + 4) > 0 || ri(m, e + 0x20) > 0)) {
    const double since = double(ri(m, m.g(0x159554)) - ri(m, s + 0x5c));
    std::int32_t n = truncate_to_int(since / double(m.rf(m.g(0xf85f9))) + m.rd(m.g(0xf85fd))) + 1;
    n = n < 5 ? n : 5;
    wi(m, s + 0x64, ri(m, s + 0x64) - n);
    wi(m, s + 0x60, ri(m, s + 0x60) - n);
    wi(m, s + 0x64, not_below_zero(ri(m, s + 0x64)));
    wi(m, s + 0x60, not_below_zero(ri(m, s + 0x60)));
    if (ri(m, e + 0x38) != 0) wi(m, e + 0x38, ri(m, e + 0x38) - n);
    else if (ri(m, e + 4) != 0) wi(m, e + 4, ri(m, e + 4) - n);
    else if (ri(m, e + 0x20) != 0) wi(m, e + 0x20, ri(m, e + 0x20) - n);
    wi(m, e + 0x38, not_below_zero(ri(m, e + 0x38)));
    wi(m, e + 4, not_below_zero(ri(m, e + 4)));
    wi(m, e + 0x20, not_below_zero(ri(m, e + 0x20)));
    if (ri(m, s + 0x60) == 0 && flag != 0) wi(m, flag, percent(m, s + 0x34, s + 0x38, 0xf8605));
    wi(m, s + 0x5c, ri(m, m.g(0x159554)) + 0x123);
  }
  if (gauge != 0) {
    wi(m, gauge + 4, percent(m, s + 0x60, s + 0x70, 0xf860d));
    wi(m, gauge, percent(m, s + 0x64, s + 0x70, 0xf860d));
  }
  wi(m, e + 0x64, ri(m, e + 0x64) + ri(m, s + 0x64));
  wi(m, e + 0x60, ri(m, e + 0x60) + ri(m, s + 0x64));
}

namespace {
void gauge_follow(Mem& m, std::uint32_t s, std::uint32_t gauge, std::uint32_t value, std::uint32_t read,
                  std::uint32_t write, std::uint32_t k) {
  const std::int32_t step = truncate_to_int(1.0 / double(ri(m, s + 0x38)) * m.rd(m.g(k)));
  std::int32_t v = percent(m, s + value, s + 0x38, k);
  const std::int32_t diff = ri(m, gauge + read) - v;
  if (diff != 0) {
    const std::int32_t mag = diff > 0 ? diff : -diff;
    if (mag < step) v += diff > 0 ? 1 : diff < 0 ? -1 : 0;
  }
  wi(m, gauge + write, v);
}
}  // namespace

void gauge_wanted(Mem& m, std::uint32_t s, std::uint32_t gauge) { gauge_follow(m, s, gauge, 0x34, 4, 0, 0xf8665); }
void gauge_working(Mem& m, std::uint32_t s, std::uint32_t gauge) { gauge_follow(m, s, gauge, 0x30, 0, 4, 0xf865d); }

void system_repair(Mem& m, std::uint32_t record, std::uint32_t s) {
  const std::uint32_t e = record + 0x58;
  const std::uint32_t gauge = m.r32(s + 0x88);
  const bool players = record == m.r32(m.g(0x1896a8));
  auto clock = [&] { return ri(m, m.g(0x159554)); };
  if (ri(m, s + 0x60) > 0) {
    if (gauge != 0) {
      wi(m, gauge, 0);
      wi(m, gauge + 4, 0);
    }
    return;
  }
  if (!players) wi(m, s + 0x34, ri(m, s + 0x38));
  const std::int32_t mode = ri(m, m.g(0x167744));
  if (ri(m, s + 0x4c) != 0 && (mode == 7 || mode == 9)) {
    float t = float(double(clock() - ri(m, s + 0x48)) / m.rd(m.g(0xf8625)));
    t = float(1.0 > double(t) ? double(t) : 1.0);
    t = float(double(ri(m, s + 0x4c)) * double(t));
    if (!(1.0 > double(t))) {
      if (!(double(ri(m, e + 0x38)) >= double(t))) {
        wi(m, s + 0x30, ri(m, s + 0x30) - truncate_to_int(t));
        wi(m, s + 0x30, not_below_zero(ri(m, s + 0x30)));
      } else {
        wi(m, e + 0x38, ri(m, e + 0x38) - truncate_to_int(t));
      }
      wi(m, s + 0x48, clock());
    }
  }
  if ((!players || m.r8(m.r32(m.g(0x1896a0)) + 0xac) != 0) && clock() > ri(m, s + 0x58)) {
    if (ri(m, s + 0x98) != ri(m, s + 0x30)) {
      if (ri(m, s + 0x90) != 0) wi(m, s + 0x98, ri(m, s + 0x98) < ri(m, s + 0x90) ? ri(m, s + 0x98) : ri(m, s + 0x90));
      if (ri(m, s + 0x34) > ri(m, s + 0x98)) wi(m, s + 0x34, ri(m, s + 0x34) - 1);
      else if (ri(m, s + 0x34) < ri(m, s + 0x98)) wi(m, s + 0x34, ri(m, s + 0x34) + 1);
      wi(m, s + 0x34, not_below_zero(ri(m, s + 0x34)));
      wi(m, s + 0x34, ri(m, s + 0x34) < ri(m, s + 0x38) ? ri(m, s + 0x34) : ri(m, s + 0x38));
    }
    if (m.r32(s + 0x88) != 0) gauge_wanted(m, s, m.r32(s + 0x88));
  }
  if (ri(m, s + 0x34) > ri(m, s + 0x30)) {
    if (ri(m, e + 0x38) > 0 && clock() > ri(m, s + 0x58)) {
      std::int32_t n = truncate_to_int(double(clock() - ri(m, s + 0x58)) / double(ri(m, s + 0x40)) + m.rd(m.g(0xf862d))) + 1;
      n = n < 5 ? n : 5;
      wi(m, s + 0x30, ri(m, s + 0x30) + n);
      wi(m, e + 0x38, ri(m, e + 0x38) - n);
      wi(m, s + 0x58, clock() + ri(m, s + 0x40));
    }
  } else if (ri(m, s + 0x34) < ri(m, s + 0x30) && clock() > ri(m, s + 0x58)) {
    const std::uint32_t other = m.r32(e + 0x44);
    if (other != 0 && ri(m, other + 0x60) != 0 && ri(m, other + 0x64) != 0) {
      wi(m, other + 0x60, ri(m, other + 0x60) - 1);
      wi(m, other + 0x64, ri(m, other + 0x64) - 1);
      wi(m, e + 0x40, clock() + 0x123);
    } else {
      wi(m, e + 0x38, ri(m, e + 0x38) + 1);
    }
    wi(m, s + 0x30, ri(m, s + 0x30) - 1);
    wi(m, s + 0x58, clock() + (ri(m, s + 0x40) >> 1));
  }
  if (gauge != 0) gauge_working(m, s, gauge);
  wi(m, e + 0x60, ri(m, e + 0x60) + (ri(m, s + 0x34) - ri(m, s + 0x30)));
  wi(m, e + 0x64, ri(m, e + 0x64) + ri(m, s + 0x30));
}

namespace {
// The crew's wish (+0x34) one step towards +0x98 (within +0x90 when set, 0..+0x38).
void wanted_step(Mem& m, std::uint32_t s) {
  if (ri(m, s + 0x90) != 0) wi(m, s + 0x98, ri(m, s + 0x98) < ri(m, s + 0x90) ? ri(m, s + 0x98) : ri(m, s + 0x90));
  if (ri(m, s + 0x34) > ri(m, s + 0x98)) wi(m, s + 0x34, ri(m, s + 0x34) - 1);
  else if (ri(m, s + 0x34) < ri(m, s + 0x98)) wi(m, s + 0x34, ri(m, s + 0x34) + 1);
  wi(m, s + 0x34, not_below_zero(ri(m, s + 0x34)));
  wi(m, s + 0x34, ri(m, s + 0x34) < ri(m, s + 0x38) ? ri(m, s + 0x34) : ri(m, s + 0x38));
}
bool steers(Mem& m, std::uint32_t record) {  // not the player's, or the player engineers by hand
  return record != m.r32(m.g(0x1896a8)) || m.r8(m.r32(m.g(0x1896a0)) + 0xac) != 0;
}
void gauge_pair(Mem& m, std::uint32_t s, std::uint32_t gauge, std::uint32_t k1, std::uint32_t k2) {
  wi(m, gauge + 4, percent(m, s + 0x30, s + 0x38, k1));
  if (m.r8(m.r32(m.g(0x1896a0)) + 0xac) != 0) wi(m, gauge, percent(m, s + 0x34, s + 0x38, k2));
}
}  // namespace

void system_units(Mem& m, std::uint32_t record, std::uint32_t s) {
  const std::uint32_t e = record + 0x58;
  const std::uint32_t gauge = m.r32(s + 0x88);
  auto clock = [&] { return ri(m, m.g(0x159554)); };
  if (ri(m, s + 0x60) > 0) {
    if (gauge != 0) {
      wi(m, gauge, 0);
      wi(m, gauge + 4, 0);
    }
    return;
  }
  if (steers(m, record) && clock() > ri(m, s + 0x58) && ri(m, s + 0x98) != ri(m, s + 0x30)) wanted_step(m, s);
  if (ri(m, s + 0x34) > ri(m, s + 0x30)) {
    if (ri(m, e + 0x48) > 0 && clock() > ri(m, s + 0x58)) {
      for (const std::uint32_t reserve : {0x38u, 0x4u, 0x20u}) {
        if (ri(m, e + reserve) >= 0x19) {
          wi(m, e + 0x48, ri(m, e + 0x48) - 1);
          wi(m, e + reserve, ri(m, e + reserve) - 0x19);
          wi(m, s + 0x30, ri(m, s + 0x30) + 1);
          wi(m, s + 0x58, clock() + ri(m, s + 0x40));
          break;
        }
      }
    }
  } else if (ri(m, s + 0x34) < ri(m, s + 0x30) && clock() > ri(m, s + 0x58)) {
    wi(m, e + 0x48, ri(m, e + 0x48) + 1);
    wi(m, e + 0x38, ri(m, e + 0x38) + 0x14);
    wi(m, s + 0x30, ri(m, s + 0x30) - 1);
    wi(m, s + 0x58, clock() + (ri(m, s + 0x40) >> 1));
  }
  if (gauge != 0) gauge_pair(m, s, gauge, 0xf8615, 0xf861d);
}

void system_restore(Mem& m, std::uint32_t record, std::uint32_t s) {
  const std::uint32_t gauge = m.r32(s + 0x88);
  auto clock = [&] { return ri(m, m.g(0x159554)); };
  if (ri(m, s + 0x60) > 0) {
    if (gauge != 0) {
      wi(m, gauge, 0);
      wi(m, gauge + 4, 0);
    }
    return;
  }
  if (steers(m, record) && clock() > ri(m, s + 0x58) && ri(m, s + 0x98) != 0 && ri(m, s + 0x98) != ri(m, s + 0x30))
    wanted_step(m, s);
  if (ri(m, s + 0x34) > ri(m, s + 0x30)) {
    if (clock() > ri(m, s + 0x58) && ri(m, s + 0x30) < ri(m, s + 0x38)) {
      std::int32_t n = truncate_to_int(double(clock() - ri(m, s + 0x58)) / double(ri(m, s + 0x40)) + m.rd(m.g(0xf8635))) + 1;
      n = n < 5 ? n : 5;
      wi(m, s + 0x30, ri(m, s + 0x30) + n);
      wi(m, s + 0x58, clock() + ri(m, s + 0x40));
    }
  } else if (ri(m, s + 0x34) < ri(m, s + 0x30) && clock() > ri(m, s + 0x58)) {
    wi(m, s + 0x30, ri(m, s + 0x30) - 1);
    wi(m, s + 0x58, clock() + ri(m, s + 0x40));
  }
  if (gauge != 0) gauge_pair(m, s, gauge, 0xf863d, 0xf8645);
}

namespace {
// One generator of 0x72df2. `at`: its fields in the record (+0 last run, +4 next condition
// change, +8 strain count) and `out` its output; k: its constants (0xf8559.. or 0xf8599..).
struct Generator {
  std::uint32_t last, output, next, strain;
  std::uint32_t k;      // its constants: +0 minimum gap (float), +4 .. +0x2c doubles
  std::uint32_t gentle; // float: run below condition / this recovers
  std::uint32_t level;  // double: the warning level scale
  std::uint32_t wear;   // 0: wear delay (100 - condition) · 4; else doubles (a - condition) · b at wear, wear+8
  std::int32_t warning;
};
void run_generator(Mem& m, Fallback& fallback, std::uint32_t record, std::uint32_t sys, const Generator& gen, bool& strained) {
  const std::uint32_t e = record + 0x58;
  auto clock = [&] { return ri(m, m.g(0x159554)); };
  auto kd = [&](std::uint32_t off) { return m.rd(m.g(gen.k + off)); };
  float t = float(clock() - ri(m, e + gen.last));
  if (!(double(t) > double(m.rf(m.g(gen.k))))) {
    wi(m, e + gen.output, 0);
    return;
  }
  t = float(double(t) / kd(4));
  if (!(1.0 >= double(t))) t = 1.0f;
  wi(m, e + gen.last, clock());
  float ratio = float(double(ri(m, sys + 0x30)) / double(ri(m, sys + 0x38)));
  const float condition = float(double(ri(m, sys + 0x78)) / kd(0xc));
  if (!(double(ratio) < kd(0x14))) ratio = float((double(ratio) + kd(0x1c)) * kd(0x24) + 1.0);
  wi(m, e + gen.output, truncate_to_int(double(ratio) * kd(0x2c) * double(condition) * double(t)));
  if (double(ratio) > double(condition)) {
    if (ri(m, e + gen.next) < clock()) {
      if (ri(m, e + gen.strain) == 100) {
        wi(m, e + gen.strain, 99);
        wi(m, e + gen.next, clock() + 0x5af);
      } else {
        strained = true;
        wi(m, sys + 0x78, ri(m, sys + 0x78) - 1);
        if (ri(m, sys + 0x78) < 0) wi(m, sys + 0x78, 0);
        if (gen.wear != 0) {
          const std::int32_t d =
              truncate_to_int((m.rd(m.g(gen.wear)) - double(ri(m, sys + 0x78))) * m.rd(m.g(gen.wear + 8)));
          wi(m, e + gen.next, clock() + 0x5af - d);
        } else {
          wi(m, e + gen.next, clock() + 0x5af - (100 - ri(m, sys + 0x78)) * 4);
        }
      }
    }
  } else if (!(double(ratio) * double(m.rf(m.g(gen.gentle))) >= double(condition)) && ri(m, e + 0x38) > 0x19 &&
             ri(m, e + gen.next) < clock()) {
    wi(m, sys + 0x78, ri(m, sys + 0x78) + 1);
    if (ri(m, sys + 0x78) > 0x5f) wi(m, sys + 0x78, 0x5f);
    wi(m, e + gen.next, clock() + 0x110d);
  }
  const std::int32_t level = truncate_to_int(double(ratio) * double(condition) * m.rd(m.g(gen.level)));
  if (strained && record == m.r32(m.g(0x1896a8)) && (ri(m, sys + 0x78) <= 0x32 || level < 0x36))
    engineering_voice(m, fallback, std::int32_t(std::uint32_t(gen.warning)), std::int32_t(std::uint32_t(level)), m.r32(sys + 0x78));  // 0x7435b
}
}  // namespace

void power_plant(Mem& m, Fallback& fallback, std::uint32_t record) {
  const bool players = record == m.r32(m.g(0x1896a8));
  const std::uint32_t reserve_sys = players ? 0x20 : 0x11, first = players ? 0x22 : 0x13, second = players ? 0x21 : 0x12;
  const std::uint32_t e = record + 0x58;
  const std::uint32_t systems = m.r32(record + 0x20);
  auto clock = [&] { return ri(m, m.g(0x159554)); };
  bool strained = false;
  run_generator(m, fallback, record, systems + first * 0x9c, {0xc, 4, 0x10, 0x14, 0xf8559, 0xf858d, 0xf8591, 0, 0}, strained);
  run_generator(m, fallback, record, systems + second * 0x9c, {0x28, 0x20, 0x2c, 0x30, 0xf8599, 0xf85dd, 0xf85e1, 0xf85cd, 1}, strained);
  const std::uint32_t r = systems + reserve_sys * 0x9c;
  const float lost = float(ri(m, r + 0x60)), whole = float(ri(m, r + 0x70));
  std::int32_t cap;
  if (ri(m, r + 0x60) != 0) cap = truncate_to_int((double(whole) - double(lost)) / double(whole) * double(ri(m, r + 0x38)));
  else cap = ri(m, r + 0x38);
  wi(m, e + 0x38, ri(m, e + 0x38) + ((ri(m, e + 0x20) + ri(m, e + 4)) >> 1));
  wi(m, e + 0x38, ri(m, e + 0x38) < cap ? ri(m, e + 0x38) : cap);
  wi(m, e + 0x38, not_below_zero(ri(m, e + 0x38)));
  if (ri(m, r + 0x60) != 0 && ri(m, r + 0x64) != 0 && clock() > ri(m, e + 0x40)) {
    if (ri(m, e + 0x20) + ri(m, e + 4) > 0 || ri(m, e + 0x38) != 0) {
      wi(m, r + 0x60, ri(m, r + 0x60) - 1);
      wi(m, r + 0x64, ri(m, r + 0x64) - 1);
    }
    wi(m, e + 0x40, clock() + 0x123);
  }
  wi(m, r + 0x30, ri(m, e + 0x38));
  if (m.r32(r + 0x88) != 0) {
    const std::uint32_t g = m.r32(r + 0x88);
    wi(m, g + 4, percent(m, r + 0x30, r + 0x38, 0xf85e9));
    if (ri(m, g + 4) > 0x61) wi(m, g + 4, 100);
  }
}

void engineering_update(Mem& m, Fallback& fallback, std::uint32_t record, std::uint32_t esp) {
  const std::uint32_t below = esp - 0x10 - 0x28;  // 4 registers, 0x28 of locals
  auto clock = [&] { return ri(m, m.g(0x159554)); };
  const std::uint32_t blink_at = m.g(0x210d48), blink = m.g(0x210d44);
  // |a - clock| as the original computes it: the clock is read once for the sign, once more for
  // the value.
  auto gap = [&](std::uint32_t a) {
    if (ri(m, a) - clock() > 0) return ri(m, a) - clock();
    return -(ri(m, a) - clock());
  };
  if (gap(blink_at) > 0x110d) wi(m, blink_at, clock());
  const std::uint32_t e = record + 0x58, totals = record + 0xc0;
  auto system = [&](std::uint32_t k) { return m.r32(record + 0x20) + k * 0x9c; };
  if (m.r8(m.g(0x210ae4)) != 0 && ri(m, m.g(0x167744)) == 9) {
    clear_rows(m, 0x94, 0xe6, 0xed, 0xf4, 0);
    hline(m, 0xe6, 0x94, 0xed, 0x10);
    hline(m, 0xf4, 0x94, 0xed, 0x10);
    vline(m, 0x94, 0xe6, 0xf4, 0x10);
    vline(m, 0xed, 0xe6, 0xf4, 0x10);
    if (ri(m, blink_at) < clock()) {
      wi(m, blink, ri(m, blink) == 0 ? 1 : 0);
      wi(m, blink_at, clock() + 0x48);
    }
    gfx_save_state(m);
    gfx_set_target(m, 0);
    gfx_set_colours(m, 0xff, 0);
    if (ri(m, blink) != 0) gfx_text(m, 0xa5, 0xe9, m.literal(0xf8545));
    mark_dirty_rows(m, 0x94, 0xe6, 0xed, 0xf4);
    wi(m, e + 0x60, 0);
    for (std::uint32_t k = 0; k < m.r32(record + 0x24); ++k) {
      const std::uint32_t s = system(k);
      const std::uint32_t kind = m.r32(s + 0x20);
      if (kind == 2 || kind == 5 || kind == 6 || kind == 0xd) continue;
      wi(m, e + 0x60, ri(m, e + 0x60) + (ri(m, s + 0x34) - ri(m, s + 0x30)));
    }
    power_bars(m, fallback, e, esp - 0x40);  // 0x7205a
    return;
  }
  power_plant(m, fallback, record);
  wi(m, record + 0xbc, 0);
  wi(m, record + 0xb8, 0);
  if (ri(m, record + 0x54) < clock()) {
    const bool players = record == m.r32(m.g(0x1896a8));
    if (!players || m.r8(m.r32(m.g(0x1896a0)) + 0xac) != 0) {
      if (m.r32(record + 0x4c) != 0) computer_engineer(m, fallback, record, below - 4 - 4);
      else engineer_decides(m, fallback, record, false, below - 8 - 4);
    } else if (players) {
      engineer_decides(m, fallback, record, false, below - 8 - 4);
    }
    wi(m, record + 0x54, clock() + 0x5af);
  } else if (gap(record + 0x54) > 0x110d) {
    wi(m, record + 0x54, clock());
  }
  wi(m, totals + 0x20, 0);
  wi(m, totals + 0x1c, 0);
  wi(m, totals + 0x28, 0);
  wi(m, totals + 0x24, 0);
  for (std::uint32_t k = 0; k < m.r32(record + 0x24); ++k) {
    const std::uint32_t s = system(k);
    const std::uint32_t kind = m.r32(s + 0x20);
    wi(m, totals + 0x20, ri(m, totals + 0x20) + ri(m, s + 0x70));
    wi(m, totals + 0x1c, ri(m, totals + 0x1c) + ri(m, s + 0x60));
    if (kind == 5 || kind == 6) {
      system_restore(m, record, s);
    } else {
      wi(m, totals + 0x28, ri(m, totals + 0x28) + ri(m, s + 0x38));
      wi(m, totals + 0x24, ri(m, totals + 0x24) + ri(m, s + 0x30));
      if (kind == 2) system_units(m, record, s);
      else if (kind != 0xd) system_repair(m, record, s);
    }
    system_power(m, record, s);
  }
  if (record != m.r32(m.g(0x1896a8))) return;
  const std::uint32_t hull = m.r32(record + 0x20) + 0xe04;
  const std::int32_t left = percent(m, hull + 0x30, hull + 0x38, 0xf8551);
  if (left > ri(m, m.g(0x164bdc))) return;
  wi(m, m.g(0x164bdc), left);
  auto warn = [&](std::uint32_t line) {
    sound_by_id(m, fallback, std::int32_t(0x6b), std::uint8_t(0));
    sound_after(m, fallback, std::int32_t(line), std::uint8_t(0));
  };
  if (left > 0x30 && left < 0x34) warn(0x5c);
  else if (left > 0x17 && left < 0x1b) warn(0x5d);
  else if (left > 0 && left < 3) warn(0x5e);
  if (ri(m, hull + 0x30) <= 0) {
    if (ri(m, m.g(0x210d40)) == 0) {
      wi(m, m.g(0x210d40), clock() + 0x16bc);
      warn(0x5f);
    } else {
      sound_by_id(m, fallback, std::int32_t(0x6b), std::uint8_t(0));
      if (clock() > ri(m, m.g(0x210d40))) {
        wi(m, m.g(0x210ae8), 0x1fe);
        wi(m, m.g(0x210df8), 1);
      }
    }
  } else {
    wi(m, m.g(0x210d40), 0);
  }
}

void power_bars(Mem& m, Fallback& fallback, std::uint32_t e, std::uint32_t esp) {
  auto ri = [&](std::uint32_t a) { return std::int32_t(m.r32(a)); };
  if (m.r32(m.g(0x164bd0)) == m.r32(e + 0x60) && m.r32(m.g(0x164bd4)) == m.r32(e + 0x38) &&
      m.r32(m.g(0x164bd8)) == m.r32(e + 0x64))
    return;
  const std::uint32_t buf = esp - 0x20;
  auto dashes = [&](std::uint32_t text) {  // strcpy 0xb14f9
    for (std::uint32_t k = 0;; ++k) {
      const std::uint8_t ch = m.r8(m.g(text) + k);
      m.w8(buf + k, ch);
      if (ch == 0) break;
    }
  };
  auto number = [&](std::uint32_t format, std::int32_t v) {
    fallback.call(0xb0b03, {buf, m.g(format), std::uint32_t(truncate_to_int(double(v) / m.rd(m.g(format + 3))))});
  };
  auto bar = [&](std::int32_t n, std::uint32_t x0, std::uint32_t x1, std::uint8_t colour) {
    for (std::int32_t i = 0; i < n && i < 0x64; ++i)
      if (i & 1) hline(m, std::uint32_t(0x163 - i), x0, x1, colour);  // 0x35106
  };
  gfx_save_state(m);
  gfx_set_target(m, 0);
  clear_rows(m, 0x94, 0xee, 0xee, 0x164, 0);  // 0x14a94
  gfx_set_colours(m, 0xd, 0);
  std::int32_t v = ri(e + 0x60);
  if (v < 0) dashes(0xf84bc); else number(0xf84c0, v);
  std::int32_t n = 0;
  if (v > 0) {
    if (v > 0x960) v = 0x960;
    n = truncate_to_int(double(v) / double(m.rf(m.g(0xf84cb))) * m.rd(m.g(0xf84cf)));
    bar(n, 0x9d, 0xb1, 0xd);
    gfx_text(m, 0xa0, std::uint32_t(0x159 - n), buf);
  } else {
    gfx_text(m, 0xa0, 0x159, buf);
  }
  v = ri(e + 0x38) - ri(e + 0x60);
  if (v > 0x960) {
    fallback.call(0xb0b03, {buf, m.g(0xf84d7), 0x707});
    v = 0x960;
  } else if (v < 0) {
    dashes(0xf84db);
  } else {
    number(0xf84df, v);
  }
  gfx_set_colours(m, 0x10, 0);
  n = 0;
  if (v > 0) {
    n = truncate_to_int(double(v) / double(m.rf(m.g(0xf84ea))) * m.rd(m.g(0xf84ee)));
    if (n > 0x61) n = 0x64;
    bar(n, 0xb4, 0xcf, 0x10);
    gfx_text(m, 0xb8, std::uint32_t(0x159 - n), buf);
  } else {
    gfx_text(m, 0xb8, 0x159, buf);
  }
  gfx_set_colours(m, 0x23, 0);
  v = ri(e + 0x64);
  if (v < 0) dashes(0xf84f6); else number(0xf84fa, v);
  if (v > 0) {
    n = truncate_to_int(double(v) / m.rd(m.g(0xf8505)) * m.rd(m.g(0xf850d)));
    bar(n, 0xd2, 0xe6, 0x23);
    gfx_text(m, 0xd2, std::uint32_t(0x159 - n), buf);
  } else {
    gfx_text(m, 0xd2, 0x159, buf);
  }
  mark_dirty_rows(m, 0x94, 0xee, 0xee, 0x164);  // 0x345ba
  gfx_restore_state(m);
  m.w32(m.g(0x164bd0), m.r32(e + 0x60));
  m.w32(m.g(0x164bd4), m.r32(e + 0x38));
  m.w32(m.g(0x164bd8), m.r32(e + 0x64));
}

}  // namespace afu::space
