// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/astro/planets.h"

namespace afu::astro {
namespace {

constexpr std::uint16_t kOrbits[15] = {4, 7, 10, 16, 28, 52, 100, 196, 388, 772, 1540, 3076, 6148, 12292, 24548};  // 0x16053a
constexpr const char* kRoman[10] = {"I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX", "X"};          // 0x1604fc
constexpr const char* kMoonLetters[5] = {"a", "b", "c", "d", "e"};                                       // 0x160530
constexpr std::int16_t kMagnitudes[70] = {                                                               // 0x160574
    -70, -67, -64, -61, -58, -55, -53, -50, -47, -44, -40, -33, -27, -20, -13, -10, 0,  3,  7,  10, 11, 14, 17, 20,
    21,  22,  23,  25,  27,  29,  30,  31,  32,  33,  35,  37,  39,  40,  41,  43,  44, 46, 48, 50, 52, 53, 54, 55,
    57,  59,  60,  62,  65,  67,  70,  74,  77,  80,  84,  87,  90,  96,  100, 106, 110, 117, 120, 140, 160, 180};
constexpr const char* kPlanetTexts[16] = {  // 0x159e68
    "Gas supergiant planet within its star's cold zone. Thick atmosphere of hydrogen and hydrogen compounds. High core temperature. No known lifeforms.",
    "Gas giant planet within its star's cold zone. Thick atmosphere of hydrogen and hydrogen compounds. No known lifeforms.",
    "Within its star's habitable zone. Dense carbon dioxide atmosphere. Very hot surface, water only found in vapor form. No known lifeforms.",
    "Within its star's habitable zone. Newly formed, surface still molten. Atmosphere contains many hydrogen compounds, plus reactive gases and rock vapors. No known lifeforms.",
    "Within its star's habitable zone. Newly formed, surface thin. Atmosphere contains many hydrogen compounds. No known lifeforms.",
    "Within its star's habitable zone. Young world, surface still crystallizing. Atmosphere contains small amounts of toxic gases. No known lifeforms.",
    "Within its star's hot zone. Surface very hot. Atmosphere contains heavy gases and metal vapors. No known lifeforms.",
    "Small planet within its star's cold zone. Newly formed, surface still molten. Atmosphere contains many hydrogen compounds, plus reactive gases and rock vapors. No known lifeforms.",
    "Very small planet. Low gravity, surface heavily cratered. No appreciable atmosphere. No known lifeforms.",
    "Within its star's hot zone. Surface very hot. Atmosphere tenuous, with few chemically active gases. No known lifeforms.",
    "Small planet within its star's habitable zone. Tenuous atmosphere. Some water present on the surface. No known lifeforms.",
    "Small planet within its star's cold zone. Atmosphere permanently frozen. No known lifeforms.",
    "Within its star's habitable zone. Liquid surface water. Atmosphere contains significant amounts of oxygen. No known lifeforms.",
    "Within its star's habitable zone. Liquid water covers 98% of surface. Atmosphere contains significant amounts of oxygen. No known lifeforms.",
    "Gas ultragiant within its star's cold zone. High core temperature causes it to radiate visible light. Thick atmosphere of hydrogen and hydrogen compounds. No known lifeforms.",
    "Gas supergiant within its star's cold zone. High core temperature. Some liquid water is present on surface. Thick atmosphere of hydrogen and hydrogen compounds. No known lifeforms.",
};

// 0x5db1c: the orbit of place `ordinal` around a star of size (magnitude) `size`
Orbit orbit_at(int size, int ordinal) {
  const std::uint16_t base = ordinal >= 0 && ordinal < 15 ? kOrbits[ordinal] : 0;
  int v = int(std::uint32_t(base) * std::uint32_t(std::int16_t(size))) / 10;
  Orbit o;
  o.h = std::int16_t(v / 3600);
  v -= o.h * 3600;
  o.m = std::int16_t(v / 60);
  o.s = std::int16_t(v - o.m * 60);
  return o;
}

// 0x5d980 / 0x5e73d: which zone of the star an orbit is in (below 1 hot, 1..3 habitable, above cold)
int zone(int star_class, const Orbit& o) {
  const std::uint32_t v = std::uint32_t((o.seconds() * 0x400) / 0x1f2);
  std::uint32_t z;
  if (star_class < 6) z = v >> 12;
  else if (star_class < 0x10) z = v / 0xa00;
  else if (star_class < 0x1a) z = v / 0x600;
  else if (star_class < 0x24) z = v / 0x300;
  else if (star_class < 0x2e) z = v >> 9;
  else if (star_class < 0x38) z = v / 0x180;
  else z = v >> 7;
  return std::int16_t(z);
}

// 0x5d8e4: room a planet type takes
int room(int type) {
  if (type == 0xe || type == 0xf) return 6;
  if (type == 0 || type == 1) return 4;
  if (type >= 8 && type <= 0xb) return 2;
  return 4;
}

struct Maker {
  const StarSystem& st;
  Random r;
  std::int8_t room_left = 0x22;  // 0x1604f8
  int ordinal = 0;               // 0x21084e
  int moons_left = 10;           // 0x21084f
  int count = 0;                 // +0x2c

  // 0x5d78f: type a if there is room for it, else b, else 8
  int pick(const Planet& p, int a, int b) {
    const int ra = room(a), rb = room(b);
    const int rest = count - p.index;
    if (p.index == 0) {
      room_left = std::int8_t(room_left - ra);
      return a;
    }
    int limit = room_left;
    if (rest == 2) limit = room_left >> 1;
    else if (rest != 1) limit = (limit - 6) / (rest - 1);
    if (limit < ra) {
      if (limit < rb) {
        room_left = std::int8_t(room_left - 2);
        return 8;
      }
      room_left = std::int8_t(room_left - rb);
      return b;
    }
    room_left = std::int8_t(room_left - ra);
    return a;
  }

  // 0x5d355
  int planet_type(const Planet& p) {
    const int z = zone(st.star_class, p.orbit);
    const bool warm_life = st.star_class >= 0x1a && (st.flags & 0x10);
    if (z >= 1 && z <= 3) {
      if (r.upto(99) < 0x2d) {
        if (r.upto(99) < 0x5a) {
          if (r.upto(99) < 0x5d) {
            const int t = r.upto(2);
            return pick(p, t == 0 ? 3 : t == 1 ? 4 : 5, 10);
          }
          return warm_life ? pick(p, 0xd, 10) : pick(p, 2, 10);
        }
        const int t = r.upto(2);
        if (t == 0) return pick(p, 2, 10);
        if (t == 1) return pick(p, 10, 8);
        return pick(p, 8, 8);
      }
      return warm_life ? pick(p, 0xc, 10) : pick(p, 2, 10);
    }
    if (z < 1) {
      if (r.upto(99) < 0x2f) return r.upto(99) < 0x41 ? pick(p, 8, 8) : pick(p, 6, 9);
      return pick(p, 9, 8);
    }
    if (r.upto(99) >= 0x32) return pick(p, 1, 0xb);
    if (r.upto(99) >= 0x50) return pick(p, 0, 0xb);
    if (r.upto(99) >= 0x5a) return pick(p, 8, 8);
    if (r.upto(99) >= 0x5f) return pick(p, 0xb, 8);
    if (r.upto(99) >= 0x61) return pick(p, 0xf, 1);
    const int t = r.upto(2);
    if (t == 0) return pick(p, 7, 0xb);
    if (t == 2) return pick(p, 8, 8);
    return pick(p, 0xe, 0);
  }

  // 0x5dbac: a moon's orbit around planet p (as a distance from it)
  Orbit moon_orbit(const Planet& p) {
    std::uint32_t limit;
    if (p.index == 0xe) {
      limit = 0x3f;
    } else {
      const Orbit next = orbit_at(st.size, p.index + 1);
      const std::uint32_t gap = std::uint32_t(next.seconds()) - std::uint32_t(p.orbit.seconds());
      limit = (gap - gap / 10) >> 2;
    }
    if (limit > 0x3f || limit == 0) limit = 0x3f;
    std::uint32_t v = std::uint32_t(r.upto(int(std::uint16_t(limit >> 1))));
    Orbit o;
    o.h = std::int16_t(v / 3600);
    v -= std::uint32_t(o.h) * 3600;
    o.m = std::int16_t(v / 60);
    o.s = std::int16_t(int(v) - o.m * 60);
    return o;
  }

  // 0x5dee1
  int moon_type(const Orbit& o, int planet_type) {
    const int z = zone(st.star_class, o);
    if (z >= 1 && z <= 3) {
      const int t = planet_type;
      if (t == 0xc || t == 0xd || t == 5 || t == 4 || t == 3 || t == 2) return r.upto(1) == 0 ? 10 : 8;
      return 8;
    }
    if (z < 1) return planet_type == 6 && r.upto(99) > 0x2e ? 9 : 8;
    if ((planet_type == 0xe || planet_type == 0xf || planet_type == 0) && r.upto(99) > 0x31) return 1;
    if (planet_type == 1) {
      if (r.upto(99) < 0x5a) return r.upto(1) == 0 ? 0xb : 7;
      return 8;
    }
    return 8;
  }

  // 0x5cf55
  void planet(Planet& p) {
    p.seed = r.upto(0xffff);
    p.ordinal = ordinal;
    p.orbit = orbit_at(st.size, p.ordinal);
    p.type = planet_type(p);
    if (!(st.flags & 4) && r.upto(99) > 0x3b) p.flags |= 2;
    ++ordinal;
    p.name = (!st.text[0].empty() ? st.text[0] : st.name) + " " + (p.index < 10 ? kRoman[p.index] : "");
    int n = 0;
    if (moons_left >= 1 && r.upto(99) <= 0x3b) {
      n = 1;
      if (r.upto(99) > 0x3f) {
        ++n;
        if (r.upto(99) > 0x4d) {
          ++n;
          if (r.upto(99) > 0x56) ++n;
        }
      }
      if (n > moons_left) n = moons_left;
      moons_left -= n;
    }
    for (int j = 0; j < n; ++j) {
      Moon m;
      m.orbit = moon_orbit(p);
      m.seed = r.rand();
      const char last = p.name.empty() ? 0 : p.name.back();
      m.name = p.name + (last != 'X' && last != 'V' && last != 'I' ? " " : "") + kMoonLetters[j];
      m.type = moon_type(m.orbit, p.type);
      p.moons.push_back(std::move(m));
    }
    p.flags &= std::uint8_t(~1);
  }

  // 0x5dcce: may make the planet inhabited (always when `sure`)
  bool settle(Planet& p, bool sure) {
    const int next = r.upto(0xffff);
    bool yes;
    if (sure) {
      p.flags |= 0x10;
      yes = true;
    } else {
      const int t = p.type;
      if (t == 0xc || t == 0xd) yes = true;
      else if (t == 0xf) yes = r.upto(99) > 0x31;
      else if (t == 0 || t == 7) yes = r.upto(99) > 0x4f;
      else if (t == 2 || t == 4 || t == 5 || t == 6 || t == 10) yes = r.upto(99) > 0x59;
      else yes = r.upto(99) > 0x5e;
      if (yes) {
        p.flags |= 0x10;
        if (!p.moons.empty() && r.upto(99) > 0x5e) p.moons[0].flags |= 0x10;
      }
    }
    r.seed(std::uint32_t(next & 0xffff));
    return yes;
  }
};

}  // namespace

int planet_count(const StarSystem& st) {
  Random r;
  r.seed(std::uint32_t(st.seed));
  int n;
  if (!(st.flags & 1)) {
    if (r.upto(99) < 10) n = 0;
    else n = r.upto((st.flags & 2) ? 5 : 9) + 1;
  } else {
    n = r.upto(99) < 0x5a ? 0 : 1;
  }
  if (n == 0 && ((st.flags & 0x10) || (st.flags & 4))) n = 1;
  return n;
}

std::vector<Planet> make_planets(const StarSystem& st, std::uint16_t known) {
  Maker mk{st};
  mk.r.seed(std::uint32_t(st.seed));
  mk.r.upto(999);
  mk.r.upto(1);
  mk.r.upto(9);
  // 0x5ba01 seeds the generator again with the system's seed and draws from it
  mk.count = planet_count(st);
  {
    Random again;
    again.seed(std::uint32_t(st.seed));
    // the same draws planet_count made, to leave the generator where the original leaves it
    if (!(st.flags & 1)) {
      if (again.upto(99) >= 10) again.upto((st.flags & 2) ? 5 : 9);
    } else {
      again.upto(99);
    }
    mk.r = again;
  }
  std::vector<Planet> planets(std::size_t(mk.count));
  if (mk.count != 0) {
    for (int i = 0; i < mk.count; ++i) {
      planets[std::size_t(i)].index = i;
      mk.planet(planets[std::size_t(i)]);
    }
    if (mk.r.upto(99) > 0x45) {
      const int k = mk.count == 1 ? 0 : mk.r.upto(mk.count - 2);
      planets[std::size_t(k)].flags |= 1;
    }
    if (st.flags & 0x10) {
      if (st.text[1].empty()) {
        int settled = 0;
        for (Planet& p : planets) settled += mk.settle(p, false) ? 1 : 0;
        if (settled == 0) mk.settle(planets[std::size_t(mk.r.upto(mk.count - 1))], true);
      } else {
        const int k = st.text[1][0] - '0';
        if (k >= 0 && k < mk.count) mk.settle(planets[std::size_t(k)], true);
      }
    }
    for (int i = 0; i < mk.count; ++i)
      if (std::int16_t(known) & (1 << ((i + 5) & 0x1f))) planets[std::size_t(i)].state |= 2;
    if (!st.text[1].empty() && (known & 0x10)) {
      const int k = st.text[1][0] - '0';
      if (k >= 0 && k < mk.count && st.text[1].size() > 2) planets[std::size_t(k)].name = st.text[1].substr(2);
    }
  }
  // (the original then draws one number per planet into the first planet's seed)
  for (int i = 0; i < mk.count; ++i) planets[0].seed = mk.r.rand();
  return planets;
}

std::string star_class_text(int star_class) {
  static const char* kLetters = "OBAFGKM";
  const int t = std::int16_t(star_class) / 10;
  std::string s(1, kLetters[t >= 0 && t < 6 ? t : 6]);
  return s + std::to_string(std::int16_t(star_class) % 10);
}

std::string magnitude_text(int magnitude) {
  int m = std::int16_t(magnitude);
  std::string s;
  if (m < 0) {
    s = "-";
    m = -m;
  }
  return s + std::to_string(m / 10) + "." + std::to_string(m % 10);
}

int inhabited_planets(const StarSystem& st, const std::vector<Planet>& planets, std::uint16_t known) {
  int n = 0;
  for (const Planet& p : planets) n += (p.flags & 0x10) ? 1 : 0;
  if (n == 0 && st.z + st.x * 1000000 + st.y * 1000 == 0x53f7631 && (known & 0x10)) n = 1;
  return n;
}

std::string star_text(const StarSystem& st, std::uint16_t known, const std::string& place) {
  std::string t = "This is a class ";
  t += star_class_text(st.star_class);
  t += (st.flags & 1) ? " white dwarf " : " star ";
  t += "with an absolute magnitude of ";
  t += magnitude_text(st.size);
  t += ".  ";
  if (st.flags & 2) {  // 0x5cc31: the sister star
    Random r;
    r.seed(std::uint32_t(st.seed));
    int cls;
    if (r.upto(99) >= 0x23) cls = r.upto(9) + 0x3c;
    else if (r.upto(99) >= 0x55) cls = r.upto(9) + 0x32;
    else if (r.upto(99) >= 0x5c) cls = r.upto(9) + 0x28;
    else if (r.upto(99) >= 0x62) cls = r.upto(9) + 0x1e;
    else cls = r.upto(0x1d);
    t += "It belongs to a binary star system, with a class ";
    t += star_class_text(cls);
    t += " sister star ";
    t += "of absolute magnitude ";
    t += magnitude_text(cls >= 0 && cls < 70 ? kMagnitudes[cls] : 0);
    t += ". ";
  }
  if (!(known & 4) && !(known & 8)) {
    t += "This star is currently unscanned.  ";
  } else if (known & 8) {
    const std::vector<Planet> planets = make_planets(st, known);
    const int n = int(planets.size());
    if (n == 0) t += "It possesses no planets.  ";
    else if (n == 1) t += "It possesses 1 planet, ";
    else t += "It possesses " + std::to_string(n) + " planets, ";
    if (n != 0) {
      const int lived = inhabited_planets(st, planets, known);
      if (n == 1) {
        t += lived == 0 ? "which is known to be uninhabited.  " : "which is known to be inhabited.  ";
      } else {
        if (lived == 0) t += n == 2 ? "neither " : "none ";
        else if (lived == n) t += lived == 2 ? "both " : "all ";
        else t += std::to_string(lived) + " ";
        t += lived == 1 || lived == 0 ? "of which is known to be inhabited.  " : "of which are known to be inhabited.  ";
      }
    }
    if (st.flags & 4) t += place + " orbits this system.  ";
    bool belt = false;
    for (const Planet& p : planets)
      if (p.flags & 1) { belt = true; break; }
    if (belt) t += "This star system has an asteroid belt.  ";
  }
  return t;
}

std::string planet_text(const StarSystem& st, const Planet& p, std::uint16_t known) {
  if (!(known & 8)) return {};
  const std::string& over = st.text[2];
  if (!over.empty() && over[0] != 'm' && (known & 0x10) && over[0] - '0' == p.index && over.size() > 2) return over.substr(2);
  return p.type >= 0 && p.type < 16 ? kPlanetTexts[p.type] : "";
}

std::span<const char* const> planet_texts() { return kPlanetTexts; }

std::string moon_text(const Moon& m) {
  static const char* kLetters = "ABCDEFGHIJKLMN";
  const char c = m.type >= 0 && m.type < 14 ? kLetters[m.type] : (m.type == 14 ? 'S' : 'T');
  return std::string("This is a class ") + c + " moon.  ";
}

}  // namespace afu::astro
