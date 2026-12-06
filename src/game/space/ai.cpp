// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/ai.h"

#include "afu/space/flight.h"
#include "afu/space/math3d.h"
#include "afu/space/scanner.h"
#include "afu/space/stars.h"

namespace afu::space {

namespace {
std::int32_t ri(Mem& m, std::uint32_t a) { return std::int32_t(m.r32(a)); }
void wi(Mem& m, std::uint32_t a, std::int32_t v) { m.w32(a, std::uint32_t(v)); }
}  // namespace

void ship_tactics(Mem& m, Fallback& fallback, std::uint32_t ship) {
  auto clock = [&] { return ri(m, m.g(0x159554)); };
  auto kind = [&](std::uint32_t s) { return std::int32_t(m.r32(s + 0x15)) >> 24; };
  auto script_step = [&] {  // 0x7d458 every 0x12 ticks, when the ship follows its script
    if (m.r8(ship + 0x554) != 0 && m.r32(ship + 0x550) != 0 && ri(m, ship + 0x7bc) < clock() && ri(m, ship + 0x7cc) < clock()) {
      wi(m, ship + 0x7cc, clock() + 0x12);
      fallback.call(0x7d458, {m.r32(ship + 0x550)});
    }
  };
  if (kind(ship) == 6) return;
  {
    const std::uint32_t t = m.r32(ship + 0x548);
    if (t == 0 || m.r32(t + 0x24) != 0 || ri(m, m.g(0x166430)) == 0x43) {
      if (m.r8(ship + 0x554) != 0 && m.r32(ship + 0x550) != 0 && ri(m, ship + 0x7cc) < clock()) {
        fallback.call(0x7d458, {m.r32(ship + 0x550)});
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
    if (m.r32(ship + 0x548) == 0) fallback.call(0x78440, {ship});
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
    if (!(double(d) >= double(m.rf(m.g(0xf8f20))))) maybe([&] { fallback.call(0x8743d, {ship}); });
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
      maybe([&] { fallback.call(0x85e1a, {ship, 1, std::uint32_t(off)}); });
      if (players) {
        std::int32_t n = off / 0xe6;
        if (n != 0) ++n;
        const std::uint32_t items = m.r32(m.r32(m.g(0x1896a4)) + 0x28);
        for (std::uint32_t i = 0x21; i <= 0x2a; ++i) {
          const std::uint32_t item = m.r32(items + i * 0x54 + 0x20);
          if (m.r8(item + 1) != 0) {
            m.w8(item + 1, 0);
            if (ri(m, m.g(0x210e18)) == 1) fallback.call(0x315c7, {item});
            break;
          }
        }
        n = n < 9 ? n : 9;
        n = n > 0 ? n : 0;
        wi(m, m.g(0x210e94), n * 0xe6);
        const std::uint32_t item = m.r32(m.r32(m.r32(m.g(0x1896a4)) + 0x28) + std::uint32_t(n + 0x21) * 0x54 + 0x20);
        m.w8(item + 1, 1);
        if (ri(m, m.g(0x210e18)) == 1) {
          fallback.call(0x315c7, {item});
          const std::uint32_t p = m.r32(m.r32(m.r32(m.g(0x1896a4)) + 0x28) + 0x9f8);
          clear_rows(m, ri(m, p), ri(m, p + 4), ri(m, p + 8), ri(m, p + 0xc), 0);
          fallback.call(0xb0b03, {m.r32(p + 0x10), m.g(0xf8f24), std::uint32_t(n * 5)});  // sprintf "%-2d"
          fallback.call(0x27eac, {m.g(0xf8f29), std::uint32_t(n * 5)});                     // "spread: %d\n"
          fallback.call(0x318a5, {p});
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
    fallback.call(0x7865d, {});
  } else if (!(double(d) >= double(m.rf(m.g(0xf8f39)))) && !cloaked) {
    if (ri(m, m.g(0x210dc0)) == 0) fallback.call(0x785e7, {});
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
      if (players && !cloaked) fallback.call(0x77eaf, {ship});
      else fallback.call(0x27eac, {m.g(0xf8f41)});  // "Get me outa here.\n"
      wi(m, ship + 0x7bc, clock() + 0x2223);
      return;
    }
  }
  if (m.r32(target + 0x7a8) != 0) {
    wi(m, ship + 0x7bc, clock() + 0xb5e);
    if (!cloaked && ri(m, target + 0x7a8) - clock() > 0x5af) {
      fallback.call(0x7831d, {ship});
      fallback.call(0x85e1a, {ship, 1, 0x38e});
    } else if (players) {
      fallback.call(0x77eaf, {ship});
    } else {
      fallback.call(0x27eac, {m.g(0xf8f54)});  // "Get me outa here.\n"
    }
    return;
  }
  if ((m.r8(ship + 0x2a) & 0x10) && !cloaked) {
    fallback.call(0x27eac, {m.g(0xf8f67), ship});  // "%s is gonna be nuked.\n"
    fallback.call(0x78137, {ship});
    wi(m, ship + 0x7bc, clock() + 0xb5e);
    return;
  }
  if ((m.r8(target + 0x2a) & 0x10) && !cloaked) {
    fallback.call(0x27eac, {m.g(0xf8f7e), target});  // "%s is lame.\n"
    fallback.call(0x7831d, {ship});
    wi(m, ship + 0x7bc, clock() + 0xb5e);
    return;
  }
  if (m.r8(ship + 0x554) != 0) {
    script_step();
  } else if (players && m.r32(ship + 0x550) != 0 && m.r8(m.g(0x210d95)) != 0) {
    fallback.call(0x7d55e, {m.r32(m.r32(m.r32(m.g(0x211380)) + 0xc) + 0x550)});
  }
  if (double(d) > double(m.rf(m.g(0xf8f8b)))) {
    wi(m, ship + 0x7bc, clock() + 0xb5e);
    set_course();
    m.w32(ship + 0x190, 0x442f0000);  // 700.0
  } else if (double(d) > double(m.rf(m.g(0xf8f8f))) && !cloaked) {
    m.w32(ship + 0x190, 0x43fa0000);  // 500.0
    fallback.call(0x77ee9, {ship, std::uint32_t(truncate_to_int(d))});
  }
}

}  // namespace afu::space
