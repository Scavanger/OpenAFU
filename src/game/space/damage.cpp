// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/damage.h"

#include <climits>
#include <cmath>
#include <cstring>

#include "afu/space/fx.h"
#include "afu/space/scanner.h"
#include "afu/space/stars.h"

namespace afu::space {

namespace {

std::int32_t si(Mem& m, std::uint32_t a) { return std::int32_t(m.r32(a)); }

// 0xb6dca + fistp: chopped towards zero (the FPU at double precision); out of range, the
// integer indefinite.
std::int32_t chop(double x) {
  const double t = std::trunc(x);
  if (!(t >= -2147483648.0 && t <= 2147483647.0)) return INT32_MIN;
  return std::int32_t(t);
}

// The which-th shield system of an engineering record (0 if none): its address and index.
std::uint32_t find_shield(Mem& m, std::uint32_t record, std::int32_t which, std::uint32_t& index) {
  std::int32_t seen = 0;
  for (std::uint32_t i = 0; i < m.r32(record + 0x24); ++i) {
    if (si(m, m.r32(record + 0x20) + i * 0x9c + 0x20) != 7) continue;
    if (seen == which) {
      index = i;
      return m.r32(record + 0x20) + i * 0x9c;
    }
    ++seen;
  }
  return 0;
}

}  // namespace

void shield_damage(Mem& m, Fallback& fallback, std::uint32_t record, std::int32_t which, std::int32_t amount,
                   std::uint32_t frame) {
  auto clock = [&] { return si(m, m.g(0x159554)); };
  const std::uint32_t text = frame - 0x74;
  const std::uint32_t ship = m.r32(record + 0x4c);
  bool players = false;
  if (std::int32_t(m.r32(ship + 0x15)) >> 24 == 2) {
    fallback.call(0x75090, {(clock() & 1) ? 0x12u : 0x13u, 1});
    players = true;
  }
  m.w32(m.g(0x162a24), m.r32(ship + 0x1c));
  auto said_at = [&] { return m.g(0x210af4) + 4 * m.r32(m.g(0x162a24)); };
  // |said - clock| as the original computes it (the clock read twice).
  std::int32_t gap;
  if (si(m, said_at()) - clock() > 0) gap = si(m, said_at()) - clock();
  else gap = -(si(m, said_at()) - clock());
  if (gap > 0x110d) m.w32(said_at(), std::uint32_t(clock()));
  std::uint32_t index = 0;
  const std::uint32_t shield = find_shield(m, record, which, index);
  if (shield == 0) return;
  if (!(si(m, shield + 0x30) >= 0x28 || (amount >> 1) > si(m, shield + 0x30))) return;
  if (si(m, shield + 0x30) >= amount) {
    m.w32(shield + 0x30, std::uint32_t(si(m, shield + 0x30) - amount));
    if (players) fallback.call(0x75090, {0x7e, 1});
    if (si(m, said_at()) < clock()) {
      const double left = double(si(m, shield + 0x30)) / m.rd(m.g(0xf7e27));
      std::uint64_t bits;
      std::memcpy(&bits, &left, 8);
      fallback.call(0xb0b03, {text, m.g(0xf7e0c), shield, std::uint32_t(bits), std::uint32_t(bits >> 32)});  // "Shield %s holding at %4.2f"
      log_message(m, fallback, m.r32(m.g(0x162a24)), text);
      m.w32(said_at(), std::uint32_t(clock() + 0x369));
    }
    const std::int32_t roll = std::int32_t(random_below(m, 100));
    if (roll < std::int32_t(fallback.call(0x6eca1, {0, m.r32(shield + 0x30)}))) {
      const std::uint32_t parts = fallback.call(0x749e7, {m.r32(record + 0x28 + index * 4), 0});
      const std::uint32_t hurt = fallback.call(0x6e572, {parts});
      if (hurt != 0 && players) fallback.call(0x6f793, {hurt});
      fallback.call(0x8f45c, {ship, 3, m.r32(ship + 0xc8) | 0x8000});
    } else if (players) {
      fallback.call(0x75090, {0x31, 0});
    }
    fallback.call(0x76b95, {ship});
    return;
  }
  start_explosion(m, fallback, ship);
  if (m.r32(ship + 0x11c) != 0) {
    const std::uint32_t k = random_below(m, m.r32(m.r32(ship + 0x11c)) - 1);
    swap_texture(m, fallback, ship, std::int32_t(k));
  }
  if (players) {
    const std::uint32_t sound = (clock() & 1) ? 0xf7e2f : 0xf7e3c;  // "hullhit1.mac" / "hullhit2.mac"
    const std::uint32_t volume = fallback.call(0x13b74, {});
    fallback.call(0x74bb4, {m.g(sound), 2, 8, 1, volume});
  }
  amount -= si(m, shield + 0x30);
  m.w32(shield + 0x30, 0);
  m.w32(shield + 0x34, 0);
  if (si(m, said_at()) < clock()) {
    fallback.call(0xb0b03, {text, m.g(0xf7e49), shield});  // "Shield %s penetrated."
    log_message(m, fallback, m.r32(m.g(0x162a24)), text);
    m.w32(said_at(), std::uint32_t(clock() + 0x246));
  }
  for (std::int32_t k = 0;;) {
    const std::uint32_t parts = fallback.call(0x749e7, {m.r32(record + 0x28 + index * 4), std::uint32_t(k)});
    if (parts != 0) {
      const std::int32_t rate = si(m, m.g(0x210e10));
      std::int32_t steady = 0x123 / rate > 0x1e ? 0x1e : 0x123 / rate;
      if (steady < 1) steady = 1;
      const std::uint32_t range = std::uint32_t(0x23 - steady);
      std::int32_t sum = std::int32_t(random_below(m, range));
      sum += std::int32_t(random_below(m, range));
      sum += std::int32_t(random_below(m, range));
      amount -= sum / 3;
      if (amount <= 0) break;
      const std::uint32_t unit = fallback.call(0x74897, {parts});
      if (unit != 0) {
        std::int32_t r = std::int32_t(random_below(m, m.r32(unit + 0x70)));
        r += std::int32_t(random_below(m, m.r32(unit + 0x70)));
        r += std::int32_t(random_below(m, m.r32(unit + 0x70)));
        const double share = double(r / 3);
        const std::int32_t half = chop(double(amount) / double(si(m, unit + 0x84) * 2)) >> 1;
        std::int32_t hurt = chop(share * double(half));
        if (hurt < si(m, unit + 0x6c)) hurt = si(m, unit + 0x6c);
        if (hurt > si(m, unit + 0x70)) hurt = si(m, unit + 0x70);
        fallback.call(0xb0b03, {text, m.g(0xf7e5f), unit});  // "Unit %s damaged"
        log_message(m, fallback, m.r32(m.g(0x162a24)), text);
        fallback.call(0x8f45c, {m.r32(record + 0x4c), 3, m.r32(ship + 0xc8) | 0x8000});
        m.w32(unit + 0x60, std::uint32_t(si(m, unit + 0x60) + hurt));
        if (si(m, unit + 0x60) > si(m, unit + 0x70)) m.w32(unit + 0x60, m.r32(unit + 0x70));
        m.w32(unit + 0x30, 0);
        amount -= si(m, unit + 0x84);
        m.w32(unit + 0x84, 1);
        if (m.r32(unit + 0x88) != 0) {
          m.w32(m.r32(unit + 0x88), 0);
          m.w32(m.r32(unit + 0x88) + 4, 0);
        }
        if (players) fallback.call(0x6f793, {unit});
      }
      fallback.call(0x2b5fd, {parts, 0});  // ListFreeAll
    }
    ++k;
    if (amount <= 0 || k >= 4) break;
  }
  if (amount > 0) fallback.call(0x6e650, {record, 1});
  fallback.call(0x76b95, {ship});
}

void torpedo_damage(Mem& m, Fallback& fallback, std::uint32_t record, std::int32_t which, std::uint32_t frame) {
  auto clock = [&] { return si(m, m.g(0x159554)); };
  const std::uint32_t text = frame - 0x78;
  std::uint32_t deck = m.r32(frame - 0x84);  // uninitialised unless a deck is hit
  const std::uint32_t ship = m.r32(record + 0x4c);
  bool players = false;
  if (std::int32_t(m.r32(ship + 0x15)) >> 24 == 2) {
    fallback.call(0x75090, {0x12, 1});
    players = true;
  }
  m.w32(m.g(0x162a24), m.r32(ship + 0x1c));
  const std::uint32_t log = m.r32(m.g(0x162a24));
  auto said_at = [&] { return m.g(0x210b14) + 4 * m.r32(m.g(0x162a24)); };
  auto say = [&](std::uint32_t t) { log_message(m, fallback, m.r32(m.g(0x162a24)), t); };
  std::uint32_t index = 0;
  const std::uint32_t shield = find_shield(m, record, which, index);
  if (shield == 0) return;
  auto parts = [&](std::uint32_t d) { return fallback.call(0x749e7, {m.r32(record + 0x28 + index * 4), d}); };
  auto hurt_deck = [&](std::uint32_t d) {
    const std::uint32_t hurt = fallback.call(0x6e572, {parts(d)});
    if (hurt != 0 && players) fallback.call(0x6f793, {hurt});
  };
  (void)log;
  if (si(m, shield + 0x30) >= 0x14) {
    m.w32(shield + 0x30, std::uint32_t(si(m, shield + 0x30) - 0x19));
    if (si(m, said_at()) < clock()) {
      fallback.call(0xb0b03, {text, m.g(0xf7f64), shield, m.r32(shield + 0x30)});  // "Photon torpedo repelled by %s"
      say(text);
      m.w32(said_at(), std::uint32_t(clock() + 0x246));
    }
    if (players) fallback.call(0x75090, {(clock() & 1) ? 0x31u : 0x7eu, 0});
    fallback.call(0x76b95, {ship});
    return;
  }
  if (si(m, said_at()) < clock()) {
    fallback.call(0xb0b03, {text, m.g(0xf7e6f), shield});  // "Photon torpedo penetrated %s"
    say(text);
    m.w32(said_at(), std::uint32_t(clock() + 0x246));
  }
  std::int32_t roll = std::int32_t(random_below(m, 100));
  if (si(m, shield + 0x70) * 2 < si(m, shield + 0x60)) roll += 0x19;
  if (m.r32(ship + 0x11c) != 0) {
    const std::uint32_t k = random_below(m, m.r32(m.r32(ship + 0x11c)) - 1);
    swap_texture(m, fallback, ship, std::int32_t(k));
  }
  if (players) {
    const std::uint32_t sound = (clock() & 1) ? 0xf7e8d : 0xf7e9a;  // "hullhit1.mac" / "hullhit2.mac"
    const std::uint32_t volume = fallback.call(0x13b74, {});
    fallback.call(0x74bb4, {m.g(sound), 2, 8, 1, volume});
  }
  bool decks = true;
  if (!(si(m, shield + 0x70) - 5 > si(m, shield + 0x60))) {
    const float speed = m.rf(ship + 0x194);
    const float size = (0.0f >= speed) ? -speed : speed;  // NaN: as it is
    if (1.0f > size) {
      decks = false;
      if (roll < 0x32) {
        fallback.call(0x8f45c, {ship, 2, m.r32(ship + 0xc8) | 0x40000});
        destroy_ship(m, fallback, ship, frame - 0x84 - 8 - 0x10);  // below the locals: argument, return, 4 registers
        fallback.call(0x76b95, {ship});
        return;
      }
    }
  }
  if (decks) {
    if (roll < 0x19) {
      deck = 0;
      fallback.call(0xb0b03, {text, m.g(0xf7ea7), random_below(m, 8)});  // "Photon penetration of deck %d."
      say(text);
      hurt_deck(deck);
    } else if (roll < 0x32) {
      deck = 1;
      fallback.call(0xb0b03, {text, m.g(0xf7ec6), random_below(m, 8) + 8});
      say(text);
      hurt_deck(0);
      hurt_deck(deck);
    } else if (roll < 0x4b) {
      deck = 2;
      fallback.call(0xb0b03, {text, m.g(0xf7ee5), random_below(m, 8) + 0x10});
      say(text);
      hurt_deck(deck);
    } else if (roll > 0x4b) {
      say(m.g(0xf7f04));  // "Photon penetration of ship core."
      fallback.call(0x6e650, {record, 0});
    }
  }
  const std::uint32_t list = parts(deck);
  if (list == 0) {
    fallback.call(0x76b95, {ship});
    return;
  }
  const std::uint32_t unit = fallback.call(0x74897, {list});
  if (unit == 0) {
    fallback.call(0x76b95, {ship});
    return;
  }
  roll = std::int32_t(random_below(m, 100));
  if (roll < 0x14) {
    say(m.g(0xf7f25));  // "Weapon blast was ineffective."
    fallback.call(0x76b95, {ship});
    return;
  }
  if (roll < 0x3c) {
    m.w32(unit + 0x60, m.r32(unit + 0x70));
    m.w32(unit + 0x30, 0);
  } else {
    std::int32_t r = std::int32_t(random_below(m, m.r32(unit + 0x70)));
    r += std::int32_t(random_below(m, m.r32(unit + 0x70)));
    r += std::int32_t(random_below(m, m.r32(unit + 0x70)));
    m.w32(unit + 0x60, std::uint32_t(si(m, unit + 0x60) + r / 3));
    m.w32(unit + 0x30, 0);
  }
  fallback.call(0xb0b03, {text, m.g(0xf7f43), unit});  // "Unit %s damaged by photon blast."
  say(text);
  fallback.call(0x8f45c, {ship, 3, m.r32(ship + 0xc8) | 0x8000});
  fallback.call(0x76b95, {ship});
}

}  // namespace afu::space
