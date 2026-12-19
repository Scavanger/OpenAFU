// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/ai.h"
#include "afu/space/levels.h"
#include "afu/space/sound.h"
#include "afu/space/tactics.h"
#include "afu/space/gfx.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "afu/space/camera.h"
#include "afu/space/flight.h"
#include "afu/space/fx.h"
#include "afu/space/math3d.h"
#include "afu/space/scanner.h"
#include "afu/space/stars.h"
#include "afu/space/weapons.h"

namespace afu::space {

namespace {
std::int32_t ri(Mem& m, std::uint32_t a) { return std::int32_t(m.r32(a)); }
void wi(Mem& m, std::uint32_t a, std::int32_t v) { m.w32(a, std::uint32_t(v)); }
}  // namespace

void ship_tactics(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t esp) {
  const std::uint32_t callee_esp = esp - 0x10 - 0xb8 - 8;  // 4 registers, 0xb8 of locals, one argument, return
  auto clock = [&] { return ri(m, m.g(0x159554)); };
  auto kind = [&](std::uint32_t s) { return std::int32_t(m.r32(s + 0x15)) >> 24; };
  auto script_step = [&] {  // 0x7d458 every 0x12 ticks, when the ship follows its script
    if (m.r8(ship + 0x554) != 0 && m.r32(ship + 0x550) != 0 && ri(m, ship + 0x7bc) < clock() && ri(m, ship + 0x7cc) < clock()) {
      wi(m, ship + 0x7cc, clock() + 0x12);
      run_tactics(m, fallback, m.r32(ship + 0x550), callee_esp);  // 0x7d458
    }
  };
  if (kind(ship) == 6) return;
  {
    const std::uint32_t t = m.r32(ship + 0x548);
    if (t == 0 || m.r32(t + 0x24) != 0 || ri(m, m.g(0x166430)) == 0x43) {
      if (m.r8(ship + 0x554) != 0 && m.r32(ship + 0x550) != 0 && ri(m, ship + 0x7cc) < clock()) {
        run_tactics(m, fallback, m.r32(ship + 0x550), callee_esp);  // 0x7d458
        wi(m, ship + 0x7cc, clock() + 0x12);
      }
      return;
    }
  }
  if (ri(m, ship + 0x7d0) > clock()) return;
  const bool players = kind(ship) == 2;
  if (players) {
    const std::uint32_t list = m.r32(m.g(0x211380));
    for (std::uint32_t k = 0; k < m.r32(list); ++k) {
      const std::uint32_t other = m.r32(list + 0x10 + 4 * k);
      if (other == m.r32(ship + 0x548) || other == ship) continue;
      if (m.r8(other + 0x2b) & 8) continue;
      if (heavy_impact(m, other)) continue;
      if (ri(m, other + 0x44) - ri(m, m.r32(ship + 0x548) + 0x44) > 0x28) {
        m.w32(ship + 0x548, other);
        break;
      }
    }
    if (m.r32(ship + 0x548) == 0) acquire_target(m, fallback, ship);
    if (m.r32(ship + 0x548) != 0) select_target(m, fallback, m.r32(ship + 0x548));
  }
  const std::uint32_t target = m.r32(ship + 0x548);
  const bool cloaked = players && (m.r8(target + 0x2b) & 8) != 0;
  float pa[3], pb[3];
  m.rfv(ship + 0x12c, pa, 3);
  m.rfv(target + 0x12c, pb, 3);
  const float d = distance(pa, pb);
  // The computer's ships act on a third of their chances unless [0x18955c].
  auto maybe = [&](auto act) {
    if (!players && ri(m, m.g(0x18955c)) == 0) {
      if (random_below(m, 3) == 1) act();
    } else {
      act();
    }
  };
  if (ri(m, ship + 0x7b8) < clock() && !cloaked) {
    wi(m, ship + 0x7b8, clock() + 0x5af);
    if (!(double(d) >= double(m.rf(m.g(0xf8f20))))) maybe([&] { fire_phasers(m, fallback, ship, callee_esp); });
    const std::uint32_t pos = ship + 0x12c;
    float a[3], b[3], c[3], e[3], mat[9];
    a[0] = m.rf(target + 0x12c) - m.rf(pos);
    a[1] = m.rf(pos + 8) - m.rf(target + 0x134);
    a[2] = m.rf(target + 0x130) - m.rf(pos + 4);
    b[0] = a[2];
    b[1] = 0.0f;
    b[2] = -a[0];
    inverse_rotation_matrix(ri(m, pos + 0x24), ri(m, pos + 0x28), ri(m, pos + 0x2c), mat);
    transform(c, a, mat);
    transform(e, b, mat);
    a[0] = c[0];
    a[2] = c[2];
    a[1] = 0.0f;
    std::int32_t yaw = angle_of(c[0], c[2]);
    const std::int32_t pitch = angle_of(-c[1], length(a));
    auto level = [](std::int32_t v) { return v < 0x200 || v > 0x3e00; };
    bool ahead;
    if (yaw > 0x1e00 && yaw < 0x2200) ahead = level(pitch);
    else ahead = (yaw > 0x3e00 || yaw < 0x200) && level(pitch);
    if (ahead) {
      std::int32_t off = (yaw + pitch) >> 1;
      if (off > 0x2000) off = 0x4000 - off;
      off = off < 0x800 ? off : 0x800;
      maybe([&] { fire_torpedoes(m, fallback, ship, 1, off, esp - 0x10 - 0xb8 - 0xc - 4); });
      if (players) {
        std::int32_t n = off / 0xe6;
        if (n != 0) ++n;
        const std::uint32_t items = m.r32(m.r32(m.g(0x1896a4)) + 0x28);
        for (std::uint32_t i = 0x21; i <= 0x2a; ++i) {
          const std::uint32_t item = m.r32(items + i * 0x54 + 0x20);
          if (m.r8(item + 1) != 0) {
            m.w8(item + 1, 0);
            if (ri(m, m.g(0x210e18)) == 1) draw_button_picture(m, item);
            break;
          }
        }
        n = n < 9 ? n : 9;
        n = n > 0 ? n : 0;
        wi(m, m.g(0x210e94), n * 0xe6);
        const std::uint32_t item = m.r32(m.r32(m.r32(m.g(0x1896a4)) + 0x28) + std::uint32_t(n + 0x21) * 0x54 + 0x20);
        m.w8(item + 1, 1);
        if (ri(m, m.g(0x210e18)) == 1) {
          draw_button_picture(m, item);
          const std::uint32_t p = m.r32(m.r32(m.r32(m.g(0x1896a4)) + 0x28) + 0x9f8);
          clear_rows(m, ri(m, p), ri(m, p + 4), ri(m, p + 8), ri(m, p + 0xc), 0);
          fallback.call(0xb0b03, {m.r32(p + 0x10), m.g(0xf8f24), std::uint32_t(n * 5)});  // sprintf "%-2d"
          fallback.call(0x27eac, {m.g(0xf8f29), std::uint32_t(n * 5)});                     // "spread: %d\n"
          draw_label(m, p);
        }
      }
    }
  }
  auto set_course = [&] {  // course to the target unless it hides
    if (!heavy_impact(m, target) && !cloaked) {
      m.wf(ship + 0x1b8, m.rf(target + 0x12c));
      m.wf(ship + 0x1bc, m.rf(target + 0x130));
      m.wf(ship + 0x1c0, m.rf(target + 0x134));
      m.w8(ship + 0x1c4, 1);
    }
  };
  if (double(d) > double(m.rf(m.g(0xf8f35))) && ri(m, m.g(0x210dc0)) != 0) {
    alert_off(m, fallback);
  } else if (!(double(d) >= double(m.rf(m.g(0xf8f39)))) && !cloaked) {
    if (ri(m, m.g(0x210dc0)) == 0) alert_on(m, fallback);
  } else {
    wi(m, ship + 0x7bc, clock() + 0x16bc);
    set_course();
    m.w32(ship + 0x190, 0x4479c000);  // 1000.0
  }
  if (!(ri(m, ship + 0x7b4) < clock())) {
    script_step();
    return;
  }
  wi(m, ship + 0x7b4, clock() + 0x5af);
  if (!(ri(m, ship + 0x44) * 3 >= ri(m, target + 0x44)) && !(ri(m, ship + 0x44) > 0x28)) {
    m.rfv(ship + 0x12c, pa, 3);
    m.rfv(target + 0x12c, pb, 3);
    if (!(double(distance(pa, pb)) >= double(m.rf(m.g(0xf8f3d))))) {
      if (players && !cloaked) {
        char t[160];
        std::snprintf(t, sizeof t, "the delegated officer takes the ship to warp: its condition %d against the target's %d, %.0f apart",
                      ri(m, ship + 0x44), ri(m, target + 0x44), double(distance(pa, pb)));
        fallback.note(t);
        warp_away(m, fallback, ship);
      }
      else fallback.call(0x27eac, {m.g(0xf8f41)});  // "Get me outa here.\n"
      wi(m, ship + 0x7bc, clock() + 0x2223);
      return;
    }
  }
  if (m.r32(target + 0x7a8) != 0) {
    wi(m, ship + 0x7bc, clock() + 0xb5e);
    if (!cloaked && ri(m, target + 0x7a8) - clock() > 0x5af) {
      sudden_impact(m, fallback, ship, callee_esp);
      fire_torpedoes(m, fallback, ship, 1, 0x38e, esp - 0x10 - 0xb8 - 0xc - 4);
    } else if (players) {
      char t[160];
      std::snprintf(t, sizeof t, "the delegated officer takes the ship to warp: the target blows up in %.1f s (self-destruct)",
                    double(ri(m, target + 0x7a8) - clock()) / 291.0);  // (0x123 ticks a second, as the countdown's messages)
      fallback.note(t);
      warp_away(m, fallback, ship);
    } else {
      fallback.call(0x27eac, {m.g(0xf8f54)});  // "Get me outa here.\n"
    }
    return;
  }
  if ((m.r8(ship + 0x2a) & 0x10) && !cloaked) {
    fallback.call(0x27eac, {m.g(0xf8f67), ship});  // "%s is gonna be nuked.\n"
    face_strong_shield(m, fallback, ship);
    wi(m, ship + 0x7bc, clock() + 0xb5e);
    return;
  }
  if ((m.r8(target + 0x2a) & 0x10) && !cloaked) {
    fallback.call(0x27eac, {m.g(0xf8f7e), target});  // "%s is lame.\n"
    sudden_impact(m, fallback, ship, callee_esp);
    wi(m, ship + 0x7bc, clock() + 0xb5e);
    return;
  }
  if (m.r8(ship + 0x554) != 0) {
    script_step();
  } else if (players && m.r32(ship + 0x550) != 0 && m.r8(m.g(0x210d95)) != 0) {
    delegate_script(m, fallback, m.r32(m.r32(m.r32(m.g(0x211380)) + 0xc) + 0x550));
  }
  if (double(d) > double(m.rf(m.g(0xf8f8b)))) {
    wi(m, ship + 0x7bc, clock() + 0xb5e);
    set_course();
    m.w32(ship + 0x190, 0x442f0000);  // 700.0
  } else if (double(d) > double(m.rf(m.g(0xf8f8f))) && !cloaked) {
    m.w32(ship + 0x190, 0x43fa0000);  // 500.0
    flank_weak_shield(m, fallback, ship, truncate_to_int(d));
  }
}

std::int32_t system_health(Mem& m, std::uint32_t record, std::uint32_t first, std::uint32_t count, std::uint32_t factor) {
  if (record == 0) record = m.r32(m.g(0x1896a8));
  const std::uint32_t sys = m.r32(record + 0x20);
  std::int32_t working = 0, whole = 0;
  for (std::uint32_t k = first; k < first + count; ++k) {
    working += ri(m, sys + k * 0x9c + 0x30);
    whole += ri(m, sys + k * 0x9c + 0x38);
  }
  if (working == 0) return 0;
  return truncate_to_int(double(working) / double(whole) * m.rd(m.g(factor)));
}

void cut_wishes(Mem& m, std::uint32_t systems, std::uint32_t list, float rate) {
  for (std::uint32_t k = 0;; ++k) {
    const std::uint32_t idx = m.r32(list + 4 * k);
    if (idx == 0x23) break;
    const std::uint32_t s = systems + idx * 0x9c;
    wi(m, s + 0x98, ri(m, s + 0x98) - truncate_to_int(double(ri(m, s + 0x98)) * double(rate)));
    wi(m, s + 0x98, ri(m, s + 0x98) > 0 ? ri(m, s + 0x98) : 0);
  }
}

void wish_share(Mem& m, std::uint32_t systems, std::uint32_t list, float rate) {
  for (std::uint32_t k = 0;; ++k) {
    const std::uint32_t idx = m.r32(list + 4 * k);
    if (idx == 0x23) break;
    const std::uint32_t s = systems + idx * 0x9c;
    wi(m, s + 0x98, truncate_to_int(double(ri(m, s + 0x38)) * double(rate)));
    wi(m, s + 0x98, ri(m, s + 0x98) > ri(m, s + 0x90) ? ri(m, s + 0x98) : ri(m, s + 0x90));
  }
}

void wish_working(Mem& m, std::uint32_t systems, std::uint32_t list) {
  for (std::uint32_t k = 0;; ++k) {
    const std::uint32_t idx = m.r32(list + 4 * k);
    if (idx == 0x23) break;
    const std::uint32_t s = systems + idx * 0x9c;
    wi(m, s + 0x98, truncate_to_int(double(ri(m, s + 0x30))));
    wi(m, s + 0x98, ri(m, s + 0x98) > ri(m, s + 0x90) ? ri(m, s + 0x98) : ri(m, s + 0x90));
  }
}

namespace {
float bits(std::uint32_t b) {
  float f;
  std::memcpy(&f, &b, 4);
  return f;
}
}  // namespace

void power_strategy(Mem& m, std::uint32_t systems, std::int32_t k) {
  struct Step {
    bool cut;  // 76705, else 76794
    std::uint32_t list, rate;
  };
  static const std::vector<Step> kStrategies[11] = {
      {{true, 0x1656d4, 0x3f800000}, {true, 0x1656f4, 0x3f800000}, {true, 0x165718, 0x3f800000}},
      {{true, 0x1656d4, 0x3f800000}, {true, 0x1656f4, 0x3f4ccccd}, {true, 0x165718, 0x3f19999a}},
      {{true, 0x1656d4, 0x3f4ccccd}, {true, 0x1656f4, 0x3f4ccccd}},
      {{false, 0x16576c, 0x3f800000}, {false, 0x165730, 0x3f800000}},
      {{false, 0x16576c, 0x3f800000}, {false, 0x16579c, 0x3f800000}, {false, 0x165730, 0x3f800000}, {false, 0x165748, 0x3f800000}},
      {{false, 0x16576c, 0x3f800000}, {false, 0x16579c, 0x3f800000}, {false, 0x1657ac, 0x3f800000}, {false, 0x165730, 0x3f800000}, {false, 0x165748, 0x3f800000}},
      {{false, 0x16576c, 0x3f4ccccd}, {false, 0x16579c, 0x3f333333}, {false, 0x1657ac, 0x3f19999a}, {false, 0x165730, 0x3f800000}, {false, 0x165748, 0x3f19999a}},
      {{false, 0x16576c, 0x3f800000}, {false, 0x16579c, 0x3f4ccccd}, {false, 0x1657ac, 0x3f19999a}, {false, 0x165730, 0x3f800000}, {false, 0x165748, 0x3f333333}, {false, 0x1656d4, 0x3f800000}},
      {{false, 0x16576c, 0x3f800000}, {false, 0x16579c, 0x3f666666}, {false, 0x1657ac, 0x3f4ccccd}, {false, 0x165730, 0x3f800000}, {false, 0x165748, 0x3f666666}, {false, 0x16575c, 0x3f4ccccd}, {false, 0x1656d4, 0x3f800000}, {false, 0x1656f4, 0x3f666666}},
      {{false, 0x1657bc, 0x3f800000}},
      {{false, 0x1657bc, 0x3f800000}},
  };
  for (const Step& st : kStrategies[k]) {
    if (st.cut) cut_wishes(m, systems, m.g(st.list), bits(st.rate));
    else wish_share(m, systems, m.g(st.list), bits(st.rate));
  }
}

std::int32_t engineer_decides(Mem& m, Fallback& fallback, std::uint32_t record, bool decide, std::uint32_t esp) {
  const std::uint32_t systems = m.r32(record + 0x20), e = record + 0x58, t = record + 0xc0;
  const std::uint32_t ship = m.r32(record + 0x4c);
  auto pct = [&](std::uint32_t a, std::uint32_t b) {
    return truncate_to_int(double(ri(m, a)) / double(ri(m, b)) * m.rd(m.g(0xf8e94)));
  };
  const std::int32_t drawn = pct(t + 0x1c, t + 0x20), working = pct(t + 0x24, t + 0x28);
  std::int32_t power = (0x32 - (drawn >> 1)) + (working >> 1);
  wi(m, t + 0x2c, drawn);
  wi(m, t + 0x30, working);
  const std::int32_t hull = system_health(m, record, 0, 8, 0xf81a3);
  std::int32_t core = system_health(m, record, 32, 3, 0xf81ab);
  const std::int32_t weapons = system_health(m, record, 13, 6, 0xf81b3);
  const std::int32_t engines = system_health(m, record, 27, 5, 0xf81bb);
  if (ship != 0) {
    auto set = [&](std::uint32_t a, std::uint8_t bit, bool on) { m.w8(a, on ? (m.r8(a) | bit) : (m.r8(a) & ~bit)); };
    set(ship + 0x2a, 0x20, !(hull > 0));
    set(ship + 0x2a, 0x40, !(weapons > 0));
    set(ship + 0x2b, 0x02, heavy_impact(m, ship));
    set(ship + 0x2a, 0x10, core == 0 || engines == 0);
  }
  if (ri(m, systems + 0x13b0) > 0x14 && ri(m, systems + 0x144c) > 0x14 && ri(m, systems + 0x14e8) > 0x14) {
    power = power + 0x23 < 100 ? power + 0x23 : 100;
    core = core + 0x23 < 100 ? core + 0x23 : 100;
  }
  const std::int32_t q = power / 10;
  if (decide && q < 0xb && q >= 0) power_strategy(m, systems, q);
  if (decide && core < 10) {
    wish_working(m, systems, m.g(0x1657bc));
    cut_wishes(m, systems, m.g(0x1656d4), bits(0x3dcccccd));
    cut_wishes(m, systems, m.g(0x1656f4), bits(0x3d4ccccd));
    if (core == 0) cut_wishes(m, systems, m.g(0x165718), bits(0x3d4ccccd));
  }
  if (hull < 10) {
    if (decide) wish_share(m, systems, m.g(0x16576c), 1.0f);
    if (core < 5 && ri(m, t + 0x30) < 5) {
      if (m.r32(ship + 0x7d4) != 0 && ri(m, ship + 0x7d4) < ri(m, m.g(0x159554))) {
        if (ship != 0) {
          destroy_ship(m, fallback, ship, esp - 0x10 - 0x54 - 4 - 4 - 0x10);  // 4 registers, 0x54 of locals, argument, return, 4 registers
        } else {
          wi(m, m.g(0x210ae8), 0x1fe);
          wi(m, m.g(0x210df8), 1);
        }
      } else {
        wi(m, ship + 0x7d4, ri(m, m.g(0x159554)) + 0x16bc);
      }
    }
  }
  if (decide && weapons < 10) wish_share(m, systems, m.g(0x165730), 1.0f);
  std::int32_t condition = power;
  condition += hull * 2;
  condition += core * 2;
  condition += weapons;
  condition += engines * 2;
  condition >>= 3;
  condition = condition > 0 ? condition : 0;
  condition = condition < 100 ? condition : 100;
  const std::uint32_t a = systems + 0x14b8, b = systems + 0x141c;
  if (decide && condition < 0x14) {
    if (condition < 0xf) wish_working(m, systems, m.g(0x1657bc));
    else if (a == 0 || b == 0) wish_working(m, systems, m.g(0x1657bc));
    if (a == 0 || b == 0) cut_wishes(m, systems, m.g(0x1656d4), bits(0x3e800000));
    m.w32(a + 0x98, m.r32(a + 0x38));
    m.w32(b + 0x98, m.r32(b + 0x38));
  } else {
    wi(m, a + 0x98, truncate_to_int(double(ri(m, e + 0x30)) / m.rd(m.g(0xf8e9c)) * double(ri(m, a + 0x38))));
    wi(m, b + 0x98, truncate_to_int(double(ri(m, e + 0x14)) / m.rd(m.g(0xf8e9c)) * double(ri(m, b + 0x38))));
  }
  if (decide && ri(m, e + 0x30) < 0xf) wi(m, a + 0x98, truncate_to_int(double(ri(m, a + 0x38)) * m.rd(m.g(0xf8ea4))));
  if (decide && ri(m, e + 0x14) < 0xf) wi(m, b + 0x98, truncate_to_int(double(ri(m, b + 0x38)) * m.rd(m.g(0xf8eac))));
  fallback.call(0x27eac, {m.g(0xf8eb4), std::uint32_t(condition)});  // "enterprise hps: %d\n"
  return condition;
}

std::int32_t enemy_condition(Mem& m, Fallback& fallback, std::uint32_t record) {
  const std::uint32_t ship = m.r32(record + 0x4c);
  const std::int32_t hull = system_health(m, record, 0, 6, 0xf8183);
  const std::int32_t engines = system_health(m, record, 17, 3, 0xf818b);
  const std::int32_t sensors = system_health(m, record, 8, 4, 0xf8193);
  const std::int32_t weapons = system_health(m, record, 15, 2, 0xf819b);
  auto set = [&](std::uint32_t a, std::uint8_t bit, bool on) { m.w8(a, on ? (m.r8(a) | bit) : (m.r8(a) & ~bit)); };
  set(ship + 0x2a, 0x20, !(hull > 0));
  set(ship + 0x2a, 0x40, !(sensors > 0));
  set(ship + 0x2b, 0x02, heavy_impact(m, ship));
  set(ship + 0x2a, 0x10, engines == 0 || weapons == 0);
  std::int32_t sum = hull * 2;
  sum += engines * 3;
  sum += sensors;
  sum += weapons * 2;
  fallback.call(0x27eac, {m.g(0xf8e85), std::uint32_t(sum >> 3)});  // "enemy hps: %d\n"
  return sum >> 3;
}

void computer_engineer(Mem& m, Fallback& fallback, std::uint32_t record, std::uint32_t esp) {
  if (record == 0) return;
  const bool players = record == m.r32(m.g(0x1896a8));
  const std::uint32_t ship = m.r32(record + 0x4c);
  if (ship == 0) {  // "Entity pointer within system is null."
    fallback.call(0x27eac, {m.g(0xf8e02), m.g(0xf8ddc)});
    fallback.call(0x27eac, {m.g(0xf8e19), m.g(0xf8e06), 0x1a2});
    const std::uint32_t r = fallback.call(0x12e60, {});
    fallback.call(0x1422c, {0, m.g(0xf8e3d), r});
  }
  std::int32_t condition;
  if (players) {
    condition = engineer_decides(m, fallback, record, true, esp - 0x10 - 0x10 - 8 - 4);  // 4 registers, 0x10 of locals, 2 arguments, return
  } else {
    condition = enemy_condition(m, fallback, record);
    if ((m.r32(ship + 0x1a8) & 0x7fffffff) == 0 && condition < 0x14 && m.r32(ship + 0x7a8) == 0 && m.r32(ship + 0x7c4) == 0) {
      log_message(m, fallback, m.r32(ship + 0x1c), m.literal(0xf8e63));  // "Engaging self-destruct mechanism."
      fallback.note("a computer ship engages its self-destruct (condition " + std::to_string(condition) + "), 20 s");
      wi(m, ship + 0x7a8, ri(m, m.g(0x159554)) + 0x16bc);
      sound_later(m, fallback, std::int32_t(0x80), std::int32_t(0x246), std::uint8_t(1));
      sound_later(m, fallback, std::int32_t(0x80), std::int32_t(0x5af), std::uint8_t(1));
    }
  }
  wi(m, ship + 0x44, condition);
  wi(m, record + 0xf4, condition);
}

std::int32_t strongest_shield(Mem& m, Fallback& fallback, std::uint32_t record) {
  std::int32_t best = 0, index = -1;
  if (record == 0) return -1;
  const std::int32_t count = record == m.r32(m.g(0x1896a8)) ? 8 : 2;
  for (std::int32_t k = 0; k < count; ++k) {
    const std::uint32_t s = m.r32(record + 0x20) + std::uint32_t(k) * 0x9c;
    if (ri(m, s + 0x30) > best) {
      best = ri(m, s + 0x30);
      index = k;
    }
  }
  if (index == -1) return 0;
  fallback.call(0x27eac, {m.g(0xf8fb3), record, m.r32(record + 0x20) + std::uint32_t(index) * 0x9c});  // "%s is projecting strong shield %s\n"
  return index;
}

std::int32_t weakest_shield(Mem& m, Fallback& fallback, std::uint32_t record) {
  std::int32_t least = 0x270f, index = -1;
  if (record == 0) return -1;
  const std::int32_t count = record == m.r32(m.g(0x1896a8)) ? 8 : 2;
  for (std::int32_t k = 0; k < count; ++k) {
    const std::uint32_t s = m.r32(record + 0x20) + std::uint32_t(k) * 0x9c;
    if (ri(m, s + 0x30) < least) {
      least = ri(m, s + 0x30);
      index = k;
    }
  }
  fallback.call(0x27eac, {m.g(0xf8f93), record, m.r32(record + 0x20) + std::uint32_t(index * 0x9c)});
  return index;
}

void face_strong_shield(Mem& m, Fallback& fallback, std::uint32_t ship) {
  const std::uint32_t target = m.r32(ship + 0x548);
  if (target == 0 || m.r32(target + 0x24) != 0 || (m.r8(target + 0x28) & 0x80)) return;
  std::uint32_t x = std::uint32_t(strongest_shield(m, fallback, m.r32(ship + 0x564)));
  x ^= hit_side(m, ship, target + 0x12c);
  m.w32(ship + 0x164, (x & 1) ? 0x42960000u : 0u);
  m.w32(ship + 0x168, (x & 2) ? 0x42960000u : 0u);
  m.w32(ship + 0x160, (x & 4) ? 0x42960000u : 0u);
}

void flank_weak_shield(Mem& m, Fallback& fallback, std::uint32_t ship, std::int32_t distance) {
  const std::uint32_t target = m.r32(ship + 0x548);
  if (target == 0 || m.r32(target + 0x24) != 0 || (m.r8(target + 0x28) & 0x80) || heavy_impact(m, target)) return;
  const std::uint32_t side = std::uint32_t(weakest_shield(m, fallback, m.r32(target + 0x564)));
  const float off[3] = {float((side & 1) ? distance : -distance), float((side & 2) ? distance : -distance),
                        float((side & 4) ? distance : -distance)};
  float turn[12], out[3];
  rotation_matrix(ri(m, target + 0x150), ri(m, target + 0x154), ri(m, target + 0x158), turn);
  transform(out, off, turn);
  m.wf(ship + 0x1b8, float(double(m.rf(target + 0x12c)) + double(out[0])));
  m.wf(ship + 0x1bc, float(double(m.rf(target + 0x130)) + double(out[2])));
  m.wf(ship + 0x1c0, float(double(m.rf(target + 0x134)) - double(out[1])));
  m.w8(ship + 0x1c4, 1);
}

void sudden_impact(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t esp) {
  fallback.call(0x27eac, {m.g(0xf8fd6), ship});  // "%s performing sudden impact.\n"
  float a[3], b[3];
  m.rfv(ship + 0x12c, a, 3);
  m.rfv(m.r32(ship + 0x548) + 0x12c, b, 3);
  const float d = distance(a, b);
  for (std::uint32_t k = 0; k < 3; ++k) m.w32(ship + 0x1b8 + 4 * k, m.r32(m.r32(ship + 0x548) + 0x12c + 4 * k));
  m.w8(ship + 0x1c4, 1);
  if (!(double(d) > double(m.rf(m.g(0xf8ff4))))) {
    m.w32(ship + 0x190, 0);
    if (!(m.r8(m.r32(ship + 0x548) + 0x2b) & 8)) {
      fire_torpedoes(m, fallback, ship, 1, 0, esp - 0x10 - 0xc - 0xc - 4);
      fire_phasers(m, fallback, ship, esp - 0x10 - 0xc - 8);
    }
  } else {
    m.w32(ship + 0x190, 0x43fa0000);
    fire_torpedoes(m, fallback, ship, 1, 0, esp - 0x10 - 0xc - 0xc - 4);
  }
}

void warp_away(Mem& m, Fallback& fallback, std::uint32_t ship) {
  if (m.r32(ship + 0x548) != 0 && m.r32(m.r32(ship + 0x548) + 0x24) == 0) fallback.call(0x8e8c1, {ship});
}

void delegate_script(Mem& m, Fallback& fallback, std::uint32_t script) {
  if (m.r32(script + 0x14) == 0) {
    fallback.call(0x27eac, {m.g(0xf9e2d)});  // "No kernel page for delegation\n"
    return;
  }
  m.w32(script + 0xc, m.r32(script + 0x14));
  m.w32(script + 0x58, 1);
}

void alert_off(Mem& m, Fallback& fallback) {
  if (m.r8(m.g(0x210d54)) != 0) return;
  if (m.r8(m.g(0x210df4)) & 4) redraw_panels(m);  // 0x826ff
  if (m.r8(m.g(0x210df4)) & 1) weapon_buttons_on(m);  // 0x6d1b4
  if (m.r32(m.g(0x210dc0)) != 0) m.w8(m.g(0x210e04), 1);
  m.w32(m.g(0x210dc0), 0);
}

void alert_on(Mem& m, Fallback& fallback) {
  if (m.r8(m.g(0x210d54)) != 0) return;
  const std::uint32_t objects = m.r32(m.g(0x211380));
  if (objects != 0 && m.r32(objects) == 2 && std::int32_t(m.r32(m.r32(objects + 0x14) + 0x15)) >> 24 == 8) return;
  if (m.r8(m.g(0x210df4)) & 4) reset_panel_buttons(m);  // 0x826a4
  if (m.r8(m.g(0x210df4)) & 1) weapon_buttons_off(m);  // 0x6d13c
  if (m.r32(m.g(0x210dc0)) != 0) m.w8(m.g(0x210e04), 1);
  m.w32(m.g(0x210dc0), 1);
}

std::uint32_t choose_target(Mem& m, Fallback& fallback, std::uint32_t index) {
  const std::uint32_t list = m.r32(m.g(0x211380));
  if (index >= m.r32(list)) return 0;
  const std::uint32_t object = m.r32(list + 0x10 + 4 * index);
  if (std::int32_t(m.r32(object + 0x15)) >> 24 == 2) return 0;
  if (m.r32(object + 0x24) != 0) return 0;
  if (heavy_impact(m, object)) return 0;
  if (m.r32(list + 4) != 0) m.w32(m.r32(list + 4) + 0xc8, 1);
  m.w32(list + 8, index);
  m.w32(list + 4, object);
  m.w32(m.r32(list + 4) + 0xc8, 2);
  select_target(m, fallback, m.r32(list + 4));
  if (m.r32(list + 0xc) != 0) m.w32(m.r32(list + 0xc) + 0x548, m.r32(list + 4));
  return m.r32(list + 4);
}

void acquire_target(Mem& m, Fallback& fallback, std::uint32_t ship) {
  std::uint32_t seen = 0;
  const bool players = std::int32_t(m.r32(ship + 0x15)) >> 24 == 2;
  for (std::uint32_t i = 0; i < m.r32(m.r32(m.g(0x211380))); ++i) {
    const std::uint32_t other = m.r32(m.r32(m.g(0x211380)) + 0x10 + 4 * i);
    if (other == 0 || other == m.r32(ship + 0x548) || other == ship) continue;
    seen = players ? other : m.r32(m.r32(m.g(0x211380)) + 0xc);
    if (m.r8(other + 0x2b) & 8) continue;
    if (!(m.r8(ship + 0x28) & 4)) continue;
    float a[3], b[3];
    m.rfv(ship + 0x12c, a, 3);
    m.rfv(other + 0x12c, b, 3);
    const float d = distance(a, b);
    if (double(d) > double(m.rf(m.g(0xf8ff8)))) continue;
    if (heavy_impact(m, other)) continue;
    if (m.r32(ship + 0x548) != 0 && !(ri(m, other + 0x44) - ri(m, m.r32(ship + 0x548) + 0x44) > 0x28)) continue;
    m.w32(ship + 0x548, other);
    break;
  }
  if (m.r32(ship + 0x548) == 0 && m.r32(m.r32(m.g(0x211380))) > 1) m.w32(ship + 0x548, seen);
  if (m.r32(ship + 0x548) != 0) choose_target(m, fallback, m.r32(m.r32(ship + 0x548) + 0x1c));
}

std::int32_t fight_standing(Mem& m, std::uint32_t ship) {
  std::int32_t mine, theirs;
  if (std::int32_t(m.r32(ship + 0x15)) >> 24 == 2) {
    mine = ri(m, ship + 0x44);
    theirs = ri(m, m.r32(ship + 0x548) + 0x44);
  } else {
    mine = ri(m, m.r32(m.r32(m.g(0x211380)) + 0xc) + 0x44);
    theirs = ri(m, ship + 0x44);
  }
  const std::int32_t d = mine - theirs;
  const std::int32_t size = d > 0 ? d : -d;
  if (size < 0x1d) return 5;
  if (d > 0) return d <= 0x31 ? 7 : 10;
  return d >= -0x31 ? 6 : 9;
}

namespace {
// The event record the script interpreter reads (event, self, other, who, x, y).
void event_record(Mem& m, std::uint32_t at, std::uint8_t event, std::uint32_t self) {
  m.w8(at, event);
  m.w32(at + 4, self);
  m.w32(at + 8, 0xffffffff);
  m.w32(at + 0xc, 0);
  m.w32(at + 0x10, 0xffffffff);
  m.w32(at + 0x14, 0xffffffff);
}
}  // namespace

void ship_event(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t event, std::uint32_t esp) {
  const std::uint32_t record = esp - 0x10 - 0x28;
  std::uint32_t result = 0;
  if (m.r32(event * 4 + ship + 0xd0) == 0) return;
  const std::uint32_t flags = m.r32(ship + 0x564) + 0xc0;
  const std::uint32_t bit = 1u << (event & 0x1f);
  if (bit & m.r32(flags + 8)) return;
  m.w32(flags + 8, m.r32(flags + 8) | bit);
  event_record(m, record, 2, m.r32(ship + 0xcc));
  const std::uint32_t script = m.r32(event * 4 + ship + 0xd0);
  if (m.r32(script) != 0) {
    result |= fallback.call(0xa5939, {record, m.r32(script)});  // EvaluateCondition
    if ((result & 0xffff5fff) == 0) fallback.call(0xa27a7, {record, m.r32(script + 4)});  // RunResults
  } else {
    fallback.call(0xa27a7, {record, m.r32(script + 4)});
  }
  script_effects(m, fallback);
}

void clear_script_request(Mem& m) {
  m.w16(m.g(0x211580), 0xffff);
  m.w8(m.g(0x211584), 0xff);
  m.w32(m.g(0x21157c), 0xffffffff);
  m.w16(m.g(0x211582), 0xffff);
  m.w32(m.g(0x167f8c), 0xffffffff);
}

bool script_effects(Mem& m, Fallback& fallback) {
  auto room_change = [&] {
    const std::uint32_t r = m.r32(m.g(0x2115b8));
    return m.r32(r + 0x20) == 0xfe && (m.r32(r + 0x24) == 0 || m.r32(r + 0x24) == 0x5f);
  };
  auto exit_code = [&] { return (m.r32(m.r32(m.g(0x2115b8)) + 0x28) << 8) | 0xfe; };
  auto quiet_alert_off = [&] {
    m.w8(m.g(0x210d54), 0);
    alert_off(m, fallback);
    m.w8(m.g(0x210d54), 1);
  };
  auto request = [&] { return std::int32_t(m.r32(m.g(0x211581))) >> 24; };
  bool talked = false;
  if (room_change()) {
    quiet_alert_off();
    m.w32(m.g(0x210ae8), exit_code());
    m.w32(m.g(0x210df8), 1);
  }
  if (request() == -1) return false;
  const std::uint8_t r = std::uint8_t(m.r8(m.g(0x211584)) - 7);
  auto leave = [&] {
    m.w8(m.g(0x210d54), 0);
    alert_off(m, fallback);
    m.w16(m.g(0x211580), 0xffff);
    m.w8(m.g(0x211584), 0xff);
    m.w16(m.g(0x211582), 0xffff);
    m.w32(m.g(0x21157c), 0xffffffff);
    m.w32(m.g(0x210df8), 1);
    m.w32(m.g(0x210ae8), 0);
    fallback.call(0x23940, {2, 2});
    fallback.call(0x14964, {0});
    m.w8(m.g(0x210d54), 1);
  };
  switch (r) {
    case 0:  // 7
      if (m.r8(m.r32(m.r32(m.g(0x211380)) + 0xc) + 0x28) & 0x80) return false;
      do {
        fallback.call(0x63278, {1, m.r32(m.g(0x21157c))});
        if (room_change()) {
          m.w8(m.g(0x210d54), 0);
          alert_off(m, fallback);
          m.w32(m.g(0x210ae8), exit_code());
          m.w8(m.g(0x210d54), 1);
          m.w32(m.g(0x210df8), 1);
        }
      } while (request() == 7 && m.r32(m.g(0x210df8)) == 0);
      redraw_space_screen(m, fallback);  // 0x77265
      talked = true;
      if (request() == 0xd) leave();
      break;
    case 1:  // 8
      sound_by_id(m, fallback, std::int32_t(0x5a), std::uint8_t(1));
      break;
    case 3:  // 10
      clear_script_request(m);
      break;
    case 4:  // 11
      quiet_alert_off();
      m.w32(m.g(0x167f8c), std::uint32_t(std::int32_t(m.r32(m.g(0x21157e))) >> 16));
      clear_script_request(m);
      break;
    case 5:  // 12
      quiet_alert_off();
      clear_script_request(m);
      break;
    case 6:  // 13
      leave();
      break;
    case 7:  // 14
      break;
    case 8:  // 15
      m.w8(m.g(0x210d54), 0);
      alert_on(m, fallback);
      m.w8(m.g(0x210d54), 1);
      m.w32(m.g(0x210dc0), 1);
      clear_script_request(m);
      break;
    case 9:  // 16
      quiet_alert_off();
      clear_script_request(m);
      for (std::uint32_t i = 0; i < m.r32(m.r32(m.g(0x211380))); ++i) {
        const std::uint32_t o = m.r32(m.r32(m.g(0x211380)) + 0x10 + 4 * i);
        if (m.r32(o + 0x7c4) == 0)
          m.w32(m.r32(m.r32(m.g(0x211380)) + 0x10 + 4 * i) + 0x7c4, m.r32(m.g(0x159554)) + (3 - i) * 0x5af);
      }
      break;
    default:
      clear_script_request(m);
      break;
  }
  return talked;
}

void hurt_entries(Mem& m, Fallback& fallback, std::uint32_t event) {
  const std::uint32_t object = m.r32(event + 4);
  if (m.r32(m.r32(object + 0x44) + 0x10) == 0 || (m.r8(object + 4) & 0x80)) return;
  fallback.call(0xa26ec, {event, m.r32(m.r32(m.r32(event + 4) + 0x44) + 0x10)});  // RunEntries
  m.w8(m.r32(event + 4) + 4, m.r8(m.r32(event + 4) + 4) | 0x80);
  m.w8(m.r32(m.r32(event + 4) + 0x44) + 0xa, 1);
  script_effects(m, fallback);
}

void ship_status(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t esp) {
  const std::uint32_t frame = esp - 0x10;
  if (ship == 0 || m.r32(ship + 0xcc) == 0 || m.r32(m.r32(ship + 0xcc) + 0x44) == 0 || m.r32(ship + 0x564) == 0) return;
  event_record(m, frame - 0x18, 6, m.r32(ship + 0xcc));
  if (m.r32(ship + 0x24) == 0 && ri(m, ship + 0x44) > 0 && ri(m, ship + 0x44) < ri(m, ship + 0x40) &&
      m.r8(m.r32(m.r32(ship + 0xcc) + 0x44) + 0xa) == 0)
    hurt_entries(m, fallback, frame - 0x18);
  const std::int32_t standing = fight_standing(m, ship);
  ship_event(m, fallback, ship, std::uint32_t(standing), frame - 0x18 - 8 - 4);  // locals, 2 arguments, return
  script_effects(m, fallback);
}

void enemy_escaped(Mem& m, Fallback& fallback) {
  const std::uint8_t kind = m.r8(m.r32(m.r32(m.g(0x211380)) + 4) + 0x18);
  std::uint32_t line = 0;
  switch (kind) {
    case 0: line = m.r8(m.g(0x167f90)) != 0 ? 0x76 : 0; break;
    case 1: line = 0x72; break;
    case 3: case 9: line = 0x74; break;
    case 5: line = 0x73; break;
    case 7: line = 0x75; break;
    default: break;
  }
  if (line != 0) sound_by_id(m, fallback, std::int32_t(line), std::uint8_t(0));
  m.w8(m.g(0x210d54), 0);
  alert_off(m, fallback);  // 0x7865d
}

std::uint32_t cycle_target(Mem& m, Fallback& fallback, std::int32_t step) {
  const std::uint32_t ships = m.r32(m.g(0x211380));
  std::uint32_t chosen = 0, index = m.r32(ships + 8);
  std::int32_t tries = 0;
  do {
    index += std::uint32_t(step);
    if (!(index < m.r32(ships)))
      index = 0;
    else if (std::int32_t(index) < 0)
      index = m.r32(ships);
    if (m.r32(ships + 0x10 + 4 * index) != 0) chosen = choose_target(m, fallback, index);  // 0x95059
    ++tries;
  } while (chosen == 0 && tries <= 8);
  if (chosen == 0) {
    m.w32(ships + 4, 0);
    const std::uint32_t box = m.r32(m.r32(m.g(0x1896a4)) + 0x98);
    m.w32(box + 0x30, 0);
    m.w32(box + 0x34, 0);
    m.w8(m.g(0x210e04), 1);
  }
  return chosen;
}

std::uint32_t object_under_mouse(Mem& m, std::uint32_t mouse) {
  const std::uint32_t ships = m.r32(m.g(0x211380));
  const std::int32_t x = std::int32_t(m.r32(mouse + 0xc)), y = std::int32_t(m.r32(mouse + 0x10));
  for (std::uint32_t i = 0; i < m.r32(ships); ++i) {
    const std::uint32_t o = m.r32(ships + 0x10 + 4 * i);
    const std::int32_t ox = std::int32_t(m.r32(o + 0x71c)), oy = std::int32_t(m.r32(o + 0x720));
    if (ox - 8 < x && x < ox + 8 && oy - 8 < y && y < oy + 8) return i;
  }
  return 0xffffffffu;
}

}  // namespace afu::space
