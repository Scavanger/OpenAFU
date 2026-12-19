// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/damage.h"
#include "afu/space/sound.h"
#include "afu/space/lists.h"
#include "afu/space/small.h"

#include <climits>
#include <cmath>
#include <cstring>
#include <tuple>

#include "afu/space/camera.h"
#include "afu/space/ai.h"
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

std::uint32_t parts_on_deck(Mem& m, Fallback& fallback, std::uint32_t list, std::uint32_t deck) {
  std::uint32_t found = 0;
  for (std::uint32_t p = list; p != 0; p = m.r32(p + 8))
    if (m.r32(m.r32(p) + 0x28) == deck) found = list_push_front(m, fallback, found, m.r32(p));  // 0x2b4c5
  return found;
}

std::uint32_t pick_part(Mem& m, Fallback& fallback, std::uint32_t list) {
  std::int32_t whole = 0, all = 0;
  for (std::uint32_t p = list; p != 0; p = m.r32(p + 8)) {
    const std::uint32_t part = m.r32(p);
    all += si(m, part + 0x84);
    if (m.r32(part + 0x60) == 0) whole += si(m, part + 0x84);
  }
  const std::int32_t roll = std::int32_t(random_below(m, std::uint32_t((whole >> 1) + whole)));
  if (roll > all) {
    fallback.call(0x27eac, {m.g(0xf86f6)});  // MonoPrint "Dud.\n"
    return 0;
  }
  std::int32_t below = 0, upto = 0;
  for (std::uint32_t p = list; p != 0; p = m.r32(p + 8)) {
    const std::uint32_t part = m.r32(p);
    if (m.r32(part + 0x60) == 0) upto += si(m, part + 0x84);
    if (roll < upto && roll > below) return part;
    below = upto;
  }
  return 0;
}

std::uint32_t concussion(Mem& m, Fallback& fallback, std::uint32_t list, std::uint32_t frame) {
  const std::uint32_t part = pick_part(m, fallback, list);
  if (part == 0 || si(m, part + 0x20) == 10) return 0;
  std::int32_t hurt = si(m, part + 0x6c);
  hurt += std::int32_t(random_below(m, std::uint32_t(hurt)));
  m.w32(part + 0x60, std::uint32_t(si(m, part + 0x60) + hurt));
  m.w32(part + 0x30, 0);
  if (m.r32(part + 0x88) != 0) {
    m.w32(m.r32(part + 0x88), 0);
    m.w32(m.r32(part + 0x88) + 4, 0);
  }
  fallback.call(0xb0b03, {frame - 0x5c, m.literal(0xf7f83), part});  // "Unit %s damaged by concussion."
  log_message(m, fallback, m.r32(m.g(0x162a24)), frame - 0x5c);
  if (si(m, part + 0x60) > si(m, part + 0x70)) m.w32(part + 0x60, m.r32(part + 0x70));
  return part;
}

std::int32_t shield_leak(Mem& m, std::uint32_t kind, std::int32_t strength, std::uint32_t frame) {
  const float s = float(strength);
  float v;
  if (kind == 0) {
    v = float((m.rd(m.g(0xf800e)) - double(s)) * m.rd(m.g(0xf8016)));
    v = float(double(v) + double(m.rf(m.g(0xf801e))));
  } else if (kind == 1) {
    v = float((m.rd(m.g(0xf8022)) - double(s)) * m.rd(m.g(0xf802a)));
    v = float(double(v) + double(m.rf(m.g(0xf8032))));
  } else if (kind == 2) {
    v = float((m.rd(m.g(0xf8036)) - double(s)) * m.rd(m.g(0xf803e)));
  } else {
    v = m.rf(frame - 0xc);
  }
  return chop(double(v));
}

std::int32_t ship_condition(Mem& m, std::uint32_t record) {
  std::int32_t working = 0, whole = 0;
  if (record == 0) record = m.r32(m.g(0x1896a8));
  for (std::int32_t i = 0; i < si(m, record + 0x24); ++i) {
    working += si(m, std::uint32_t(i) * 0x9c + m.r32(record + 0x20) + 0x30);
    whole += si(m, std::uint32_t(i) * 0x9c + m.r32(record + 0x20) + 0x38);
  }
  if (working == 0) return 0;
  return chop(double(working) / double(whole) * m.rd(m.g(0xf81cb)));
}

void damage_voice(Mem& m, Fallback& fallback, std::uint32_t part) {
  if (part == 0) return;
  static const std::uint8_t voice[14] = {0, 0x47, 0x2f, 0x2b, 0x30, 0x49, 0x49, 0x32, 0x2e, 0, 0, 0x2d, 0x47, 0x2a};
  const std::uint32_t kind = m.r32(part + 0x20);
  if (kind < 14 && voice[kind] != 0) sound_by_id(m, fallback, std::int32_t(voice[kind]), std::uint8_t(0));
}

void core_damage(Mem& m, Fallback& fallback, std::uint32_t record, bool chance, std::uint32_t esp) {
  const std::uint32_t ship = m.r32(record + 0x4c);
  const bool players = record == m.r32(m.g(0x1896a8));
  const std::uint32_t callee = esp - 0x10 - 0x1c - 8;  // 4 registers, 0x1c of locals, argument, return
  auto log = [&](std::uint32_t text) { log_message(m, fallback, m.r32(m.g(0x162a24)), m.literal(text)); };
  auto camera = [&] { push_camera_request(m, fallback, m.r32(record + 0x4c), 3, std::int32_t(m.r32(ship + 0xc8) | 0x8000)); };
  auto clear_gauge = [&](std::uint32_t s) {
    if (m.r32(s + 0x88) != 0) {
      m.w32(m.r32(s + 0x88), 0);
      m.w32(m.r32(s + 0x88) + 4, 0);
    }
  };
  auto swap = [&] {
    const std::uint32_t k = random_below(m, m.r32(m.r32(ship + 0x11c)) - 1);
    swap_texture(m, fallback, ship, std::int32_t(k));
  };
  if (chance) {
    std::int32_t steady = 0x123 / si(m, m.g(0x210e10));
    if (steady < 1) steady = 1;
    steady = steady > 0x1e ? 0x1e : steady;
    if (std::int32_t(random_below(m, 0x1e)) > 0x28 - steady) return;
  }
  if (std::int32_t(random_below(m, 100)) < 0x14) {
    log(0xf7fa2);  // "Shields temporarily offline"
    camera();
    sound_by_id(m, fallback, std::int32_t(players ? 0x32u : 0x37u), std::uint8_t(0));
    for (std::uint32_t i = 0; i < m.r32(record + 0x24); ++i) {
      const std::uint32_t s = m.r32(record + 0x20) + i * 0x9c;
      if (si(m, s + 0x20) != 7) continue;
      m.w32(s + 0x30, 0);
      m.w32(s + 0x34, 0);
      if (random_below(m, 8) == 3) m.w32(s + 0x60, random_below(m, m.r32(s + 0x70)));
      clear_gauge(s);
    }
  }
  if (std::int32_t(random_below(m, 100)) < 0x14) {
    log(0xf7fbe);  // "Phasers offline"
    for (std::uint32_t i = 0; i < m.r32(record + 0x24); ++i) {
      const std::uint32_t s = m.r32(record + 0x20) + i * 0x9c;
      if (si(m, s + 0x20) != 1) continue;
      m.w32(s + 0x30, 0);
      m.w32(s + 0x34, 0);
      m.w32(s + 0x60, m.r32(s + 0x70));
      if (m.r32(ship + 0x11c) != 0) swap();
      clear_gauge(s);
    }
    if (players) sound_after(m, fallback, std::int32_t(0x29), std::uint8_t(0));
  }
  if (std::int32_t(random_below(m, 100)) < 0xf) {
    log(0xf7fce);  // "All major systems offline"
    camera();
    if (players) {
      sound_by_id(m, fallback, std::int32_t(0x33), std::uint8_t(1));
      sound_after(m, fallback, std::int32_t(0x34), std::uint8_t(1));
    } else {
      sound_by_id(m, fallback, std::int32_t(0x36), std::uint8_t(0));
    }
    for (std::uint32_t i = 0; i < m.r32(record + 0x24); ++i) {
      const std::uint32_t s = m.r32(record + 0x20) + i * 0x9c;
      if (m.r32(ship + 0x11c) != 0) {
        swap();
        swap();
      }
      const std::int32_t kind = si(m, s + 0x20);
      m.w32(s + 0x30, 0);
      m.w32(s + 0x34, 0);
      if (kind == 0xd || kind == 6 || kind == 5 || kind == 3 || kind == 10 || kind == 4)
        m.w32(s + 0x60, random_below(m, std::uint32_t(si(m, s + 0x70) >> 1)));
      else
        m.w32(s + 0x60, m.r32(s + 0x70));
      clear_gauge(s);
    }
  }
  for (const auto& [text, kind2, other] : {std::tuple<std::uint32_t, std::uint32_t, std::uint32_t>{0xf7fe8, 0x14b8, 0xb94},
                                           {0xf7ffa, 0x141c, 0xaf8}}) {
    if (!(std::int32_t(random_below(m, 100)) < 0x14)) continue;
    log(text);  // "Warp reactor down" / "Fusion reactor down"
    camera();
    const std::uint32_t r = m.r32(record + 0x20) + (si(m, record + 0x50) == 2 ? kind2 : other);
    m.w32(r + 0x30, 0);
    m.w32(r + 0x34, 0);
    m.w32(r + 0x60, m.r32(r + 0x70));
    if (players) sound_by_id(m, fallback, std::int32_t(0x49), std::uint8_t(0));
    clear_gauge(r);
  }
  if (std::int32_t(random_below(m, 100)) < 0xf) {
    push_camera_request(m, fallback, ship, 2, std::int32_t(m.r32(ship + 0xc8) | 0x40000));
    destroy_ship(m, fallback, ship, callee - 0x10);
  }
  ship_status(m, fallback, ship, callee);
}

void shield_damage(Mem& m, Fallback& fallback, std::uint32_t record, std::int32_t which, std::int32_t amount,
                   std::uint32_t frame) {
  auto clock = [&] { return si(m, m.g(0x159554)); };
  const std::uint32_t text = frame - 0x74;
  const std::uint32_t ship = m.r32(record + 0x4c);
  bool players = false;
  if (std::int32_t(m.r32(ship + 0x15)) >> 24 == 2) {
    sound_by_id(m, fallback, std::int32_t((clock() & 1) ? 0x12u : 0x13u), std::uint8_t(1));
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
    if (players) sound_by_id(m, fallback, std::int32_t(0x7e), std::uint8_t(1));
    if (si(m, said_at()) < clock()) {
      const double left = double(si(m, shield + 0x30)) / m.rd(m.g(0xf7e27));
      std::uint64_t bits;
      std::memcpy(&bits, &left, 8);
      fallback.call(0xb0b03, {text, m.literal(0xf7e0c), shield, std::uint32_t(bits), std::uint32_t(bits >> 32)});  // "Shield %s holding at %4.2f"
      log_message(m, fallback, m.r32(m.g(0x162a24)), text);
      m.w32(said_at(), std::uint32_t(clock() + 0x369));
    }
    const std::int32_t roll = std::int32_t(random_below(m, 100));
    if (roll < shield_leak(m, 0, si(m, shield + 0x30), frame - 0x8c - 8 - 4 - 0x10)) {
      const std::uint32_t parts = parts_on_deck(m, fallback, m.r32(record + 0x28 + index * 4), 0);
      const std::uint32_t hurt = concussion(m, fallback, parts, frame - 0x8c - 4 - 4 - 0x10);
      if (hurt != 0 && players) damage_voice(m, fallback, hurt);
      push_camera_request(m, fallback, ship, 3, std::int32_t(m.r32(ship + 0xc8) | 0x8000));
    } else if (players) {
      sound_by_id(m, fallback, std::int32_t(0x31), std::uint8_t(0));
    }
    ship_status(m, fallback, ship, frame - 0x8c - 8);
    return;
  }
  start_explosion(m, fallback, ship);
  if (m.r32(ship + 0x11c) != 0) {
    const std::uint32_t k = random_below(m, m.r32(m.r32(ship + 0x11c)) - 1);
    swap_texture(m, fallback, ship, std::int32_t(k));
  }
  if (players) {
    const std::uint32_t sound = (clock() & 1) ? 0xf7e2f : 0xf7e3c;  // "hullhit1.mac" / "hullhit2.mac"
    const std::uint32_t volume = effects_volume(m);
    play_sound(m, fallback, m.g(sound), std::int32_t(2), 8, std::uint8_t(1), volume);
  }
  amount -= si(m, shield + 0x30);
  m.w32(shield + 0x30, 0);
  m.w32(shield + 0x34, 0);
  if (si(m, said_at()) < clock()) {
    fallback.call(0xb0b03, {text, m.literal(0xf7e49), shield});  // "Shield %s penetrated."
    log_message(m, fallback, m.r32(m.g(0x162a24)), text);
    m.w32(said_at(), std::uint32_t(clock() + 0x246));
  }
  for (std::int32_t k = 0;;) {
    const std::uint32_t parts = parts_on_deck(m, fallback, m.r32(record + 0x28 + index * 4), std::uint32_t(k));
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
      const std::uint32_t unit = pick_part(m, fallback, parts);
      if (unit != 0) {
        std::int32_t r = std::int32_t(random_below(m, m.r32(unit + 0x70)));
        r += std::int32_t(random_below(m, m.r32(unit + 0x70)));
        r += std::int32_t(random_below(m, m.r32(unit + 0x70)));
        const double share = double(r / 3);
        const std::int32_t half = chop(double(amount) / double(si(m, unit + 0x84) * 2)) >> 1;
        std::int32_t hurt = chop(share * double(half));
        if (hurt < si(m, unit + 0x6c)) hurt = si(m, unit + 0x6c);
        if (hurt > si(m, unit + 0x70)) hurt = si(m, unit + 0x70);
        fallback.call(0xb0b03, {text, m.literal(0xf7e5f), unit});  // "Unit %s damaged"
        log_message(m, fallback, m.r32(m.g(0x162a24)), text);
        push_camera_request(m, fallback, m.r32(record + 0x4c), 3, std::int32_t(m.r32(ship + 0xc8) | 0x8000));
        m.w32(unit + 0x60, std::uint32_t(si(m, unit + 0x60) + hurt));
        if (si(m, unit + 0x60) > si(m, unit + 0x70)) m.w32(unit + 0x60, m.r32(unit + 0x70));
        m.w32(unit + 0x30, 0);
        amount -= si(m, unit + 0x84);
        m.w32(unit + 0x84, 1);
        if (m.r32(unit + 0x88) != 0) {
          m.w32(m.r32(unit + 0x88), 0);
          m.w32(m.r32(unit + 0x88) + 4, 0);
        }
        if (players) damage_voice(m, fallback, unit);
      }
      list_free_all(m, fallback, parts, 0);  // 0x2b5fd
    }
    ++k;
    if (amount <= 0 || k >= 4) break;
  }
  if (amount > 0) core_damage(m, fallback, record, true, frame - 0x8c - 8 - 4);
  ship_status(m, fallback, ship, frame - 0x8c - 8);
}

void torpedo_damage(Mem& m, Fallback& fallback, std::uint32_t record, std::int32_t which, std::uint32_t frame) {
  auto clock = [&] { return si(m, m.g(0x159554)); };
  const std::uint32_t text = frame - 0x78;
  std::uint32_t deck = m.r32(frame - 0x84);  // uninitialised unless a deck is hit
  const std::uint32_t ship = m.r32(record + 0x4c);
  bool players = false;
  if (std::int32_t(m.r32(ship + 0x15)) >> 24 == 2) {
    sound_by_id(m, fallback, std::int32_t(0x12), std::uint8_t(1));
    players = true;
  }
  m.w32(m.g(0x162a24), m.r32(ship + 0x1c));
  const std::uint32_t log = m.r32(m.g(0x162a24));
  auto said_at = [&] { return m.g(0x210b14) + 4 * m.r32(m.g(0x162a24)); };
  auto say = [&](std::uint32_t t) { log_message(m, fallback, m.r32(m.g(0x162a24)), t); };
  std::uint32_t index = 0;
  const std::uint32_t shield = find_shield(m, record, which, index);
  if (shield == 0) return;
  auto parts = [&](std::uint32_t d) { return parts_on_deck(m, fallback, m.r32(record + 0x28 + index * 4), d); };
  auto hurt_deck = [&](std::uint32_t d) {
    const std::uint32_t hurt = concussion(m, fallback, parts(d), frame - 0x84 - 4 - 4 - 0x10);
    if (hurt != 0 && players) damage_voice(m, fallback, hurt);
  };
  (void)log;
  if (si(m, shield + 0x30) >= 0x14) {
    m.w32(shield + 0x30, std::uint32_t(si(m, shield + 0x30) - 0x19));
    if (si(m, said_at()) < clock()) {
      fallback.call(0xb0b03, {text, m.literal(0xf7f64), shield, m.r32(shield + 0x30)});  // "Photon torpedo repelled by %s"
      say(text);
      m.w32(said_at(), std::uint32_t(clock() + 0x246));
    }
    if (players) sound_by_id(m, fallback, std::int32_t((clock() & 1) ? 0x31u : 0x7eu), std::uint8_t(0));
    ship_status(m, fallback, ship, frame - 0x84 - 8);
    return;
  }
  if (si(m, said_at()) < clock()) {
    fallback.call(0xb0b03, {text, m.literal(0xf7e6f), shield});  // "Photon torpedo penetrated %s"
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
    const std::uint32_t volume = effects_volume(m);
    play_sound(m, fallback, m.g(sound), std::int32_t(2), 8, std::uint8_t(1), volume);
  }
  bool decks = true;
  if (!(si(m, shield + 0x70) - 5 > si(m, shield + 0x60))) {
    const float speed = m.rf(ship + 0x194);
    const float size = (0.0f >= speed) ? -speed : speed;  // NaN: as it is
    if (1.0f > size) {
      decks = false;
      if (roll < 0x32) {
        push_camera_request(m, fallback, ship, 2, std::int32_t(m.r32(ship + 0xc8) | 0x40000));
        destroy_ship(m, fallback, ship, frame - 0x84 - 8 - 0x10);  // below the locals: argument, return, 4 registers
        ship_status(m, fallback, ship, frame - 0x84 - 8);
        return;
      }
    }
  }
  if (decks) {
    if (roll < 0x19) {
      deck = 0;
      fallback.call(0xb0b03, {text, m.literal(0xf7ea7), random_below(m, 8)});  // "Photon penetration of deck %d."
      say(text);
      hurt_deck(deck);
    } else if (roll < 0x32) {
      deck = 1;
      fallback.call(0xb0b03, {text, m.literal(0xf7ec6), random_below(m, 8) + 8});
      say(text);
      hurt_deck(0);
      hurt_deck(deck);
    } else if (roll < 0x4b) {
      deck = 2;
      fallback.call(0xb0b03, {text, m.literal(0xf7ee5), random_below(m, 8) + 0x10});
      say(text);
      hurt_deck(deck);
    } else if (roll > 0x4b) {
      say(m.literal(0xf7f04));  // "Photon penetration of ship core."
      core_damage(m, fallback, record, false, frame - 0x84 - 8 - 4);
    }
  }
  const std::uint32_t list = parts(deck);
  if (list == 0) {
    ship_status(m, fallback, ship, frame - 0x84 - 8);
    return;
  }
  const std::uint32_t unit = pick_part(m, fallback, list);
  if (unit == 0) {
    ship_status(m, fallback, ship, frame - 0x84 - 8);
    return;
  }
  roll = std::int32_t(random_below(m, 100));
  if (roll < 0x14) {
    say(m.literal(0xf7f25));  // "Weapon blast was ineffective."
    ship_status(m, fallback, ship, frame - 0x84 - 8);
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
  fallback.call(0xb0b03, {text, m.literal(0xf7f43), unit});  // "Unit %s damaged by photon blast."
  say(text);
  push_camera_request(m, fallback, ship, 3, std::int32_t(m.r32(ship + 0xc8) | 0x8000));
  ship_status(m, fallback, ship, frame - 0x84 - 8);
}

}  // namespace afu::space
