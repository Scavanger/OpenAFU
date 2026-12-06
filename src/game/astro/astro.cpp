// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/astro/astro.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "afu/away/panel.h"
#include "afu/away/speech.h"

namespace afu::astro {
namespace {

std::int32_t r32(const std::vector<std::uint8_t>& v, std::size_t at) {
  std::int32_t x = 0;
  if (at + 4 <= v.size()) std::memcpy(&x, &v[at], 4);
  return x;
}
std::int16_t r16(const std::vector<std::uint8_t>& v, std::size_t at) {
  std::int16_t x = 0;
  if (at + 2 <= v.size()) std::memcpy(&x, &v[at], 2);
  return x;
}
void w32(std::vector<std::uint8_t>& v, std::size_t at, std::int32_t x) { if (at + 4 <= v.size()) std::memcpy(&v[at], &x, 4); }
void w16(std::vector<std::uint8_t>& v, std::size_t at, std::int16_t x) { if (at + 2 <= v.size()) std::memcpy(&v[at], &x, 2); }

// ast_stat.dat / save block 1: the ship (+0..0x25c), then a copy of the view's state (0x84 bytes,
// 0x210258..0x2102dc in the original), then the charted flags of every system (+0x6e2, two bytes each)
constexpr std::size_t kView = 0x25c;
std::size_t at(std::uint32_t original) { return kView + (original - 0x210258u); }
constexpr std::size_t kKnown = 0x25c + 0x486;

std::uint16_t known(const Astro& a, int system_id) {
  return a.state ? std::uint16_t(r16(*a.state, kKnown + std::size_t(system_id) * 2)) : 0;
}

// the cosine table 0x15c4f4 (0x1001 floats, a quarter turn in 0x1000 steps)
float cos_table(int k) { return float(std::cos(double(k) * 3.14159265358979323846 / 8192.0)); }
// 0x5b2fa: sine and cosine of an angle in 1/0x4000 of a turn
void sin_cos(int a, float& s, float& c) {
  a &= 0x3fff;
  if (a & 0x1000) {
    if (a & 0x2000) { s = -cos_table(a - 0x3000); c = cos_table(0x4000 - a); }
    else { s = cos_table(a - 0x1000); c = -cos_table(0x2000 - a); }
  } else if (a & 0x2000) { s = -cos_table(0x3000 - a); c = -cos_table(a - 0x2000); }
  else { s = cos_table(0x1000 - a); c = cos_table(a); }
}

void put(sprite::Canvas& c, int x, int y, std::uint8_t v) {  // 0x3508c (clip: the whole screen)
  if (x >= 0 && x <= 639 && y >= 0 && y <= 479) c.pixels[std::size_t(y) * 640 + std::size_t(x)] = v;
}
void fill(sprite::Canvas& c, int x0, int y0, int x1, int y1, std::uint8_t v) {  // ClearRows
  for (int y = std::max(0, y0); y <= std::min(479, y1); ++y)
    for (int x = std::max(0, x0); x <= std::min(639, x1); ++x) c.pixels[std::size_t(y) * 640 + std::size_t(x)] = v;
}
void text(sprite::Canvas& c, const Font* f, int x, int y, const std::string& s, std::uint8_t ink = 0) {
  if (f) away::draw_text(c, *f, x, y, s, ink);
}
int width(const Font* f, const std::string& s) { return f ? away::text_width(*f, s) : 0; }

const StarSystem* system_of(const Astro& a, const Selection& s) {
  if (s.sector < 0 || s.sector >= 0x200 || s.system < 0) return nullptr;
  const auto& v = a.u->sectors[std::size_t(s.sector)].systems;
  return std::size_t(s.system) < v.size() ? &v[std::size_t(s.system)] : nullptr;
}
const SpecialPlace* special_of(const Astro& a, const Selection& s) {
  if (s.sector < 0 || s.sector >= 0x200 || s.special < 0) return nullptr;
  const auto& v = a.u->sectors[std::size_t(s.sector)].specials;
  return std::size_t(s.special) < v.size() ? &a.u->places_a[std::size_t(v[std::size_t(s.special)])] : nullptr;
}
const SpaceThing* thing_of(const Astro& a, const Selection& s) {
  if (s.sector < 0 || s.sector >= 0x200 || s.thing < 0) return nullptr;
  const auto& v = a.u->sectors[std::size_t(s.sector)].things;
  return std::size_t(s.thing) < v.size() ? &v[std::size_t(s.thing)] : nullptr;
}

// 0x49d90: the kind of what is picked (-1 nothing, 0x90 a game object)
int kind_of(const Astro& a, const Selection& s) {
  if (s.system != -1) { const StarSystem* st = system_of(a, s); return st ? st->kind : -1; }
  if (s.special != -1) { const SpecialPlace* p = special_of(a, s); return p ? p->kind : -1; }
  if (s.thing != -1) { const SpaceThing* t = thing_of(a, s); return t ? t->kind : -1; }
  return s.object == -1 ? -1 : 0x90;
}

// 0x48f70: the selected sector and the selection's place inside it
void place_selection(Astro& a) {
  a.lx = a.ly = a.lz = 0;
  if (const StarSystem* st = system_of(a, a.sel); st && a.sel.system != -1) {
    a.lx = st->x % 20; a.ly = st->y % 20; a.lz = st->z % 20;
  } else if (const SpecialPlace* p = special_of(a, a.sel); p && a.sel.special != -1) {
    a.lx = p->x % 20; a.ly = p->y % 20; a.lz = p->z % 20;
  } else if (const SpaceThing* t = thing_of(a, a.sel); t && a.sel.thing != -1) {
    a.lx = t->x % 20; a.ly = t->y % 20; a.lz = t->z % 20;
  }
  const int s = a.sel.sector;
  a.sx = s & 7;
  a.sy = s >> 3 & 7;
  a.sz = s >> 6 & 7;
}

// 0x49e6a: how far the ship is from the selection
void measure(Astro& a) {
  if (!a.state) return;
  const std::int32_t dx = r32(*a.state, 0x14) - (a.sx * 20 + a.lx);
  const std::int32_t dy = r32(*a.state, 0x18) - (a.sy * 20 + a.ly);
  const std::int32_t dz = r32(*a.state, 0x1c) - (a.lz + a.sz * 20);
  a.distance = std::sqrt(double(dx * dx + dy * dy + dz * dz));
  a.travel = a.distance;  // (the time inside the systems is added by 0x4a1b3; not needed for the charts yet)
}

// 0x4e51f: the galaxy's list: every charted system of the sectors whose alignment is shown, and the
// special places (list A)
void build_galaxy_list(Astro& a) {
  static constexpr std::int16_t kColours[5] = {174, 198, 200, 166, 204};  // 0x159ed0 by alignment
  a.list.clear();
  for (const Sector& sec : a.u->sectors) {
    const int align = sec.alignment;
    const std::int16_t colour = align >= 0 && align < 5 ? kColours[align] : 0;
    const bool shown = (a.kinds >> (align & 0x1f)) & 1;
    for (std::size_t k = 0; k < sec.systems.size(); ++k) {
      const StarSystem& st = sec.systems[k];
      const std::uint16_t kn = known(a, st.id);
      if (!(kn & 1)) continue;
      std::int16_t f = 0;
      if ((st.flags & 0x10) && (kn & 4)) f = 1;
      if (kn & 2) f |= 2;
      if (st.flags & 8) f |= 4;
      if (!shown) continue;
      const bool small = !(st.flags & 1) && st.star_class < 0x3c;  // 0x5bf6d
      ViewEntry e;
      e.s.sector = std::int16_t(sec.index);
      e.s.system = std::int16_t(k);
      e.colour = colour;
      e.flags = f;
      if (!small && !(st.flags & 0x10)) {
        if (!(st.flags & 4)) continue;
        e.s.planet = std::int16_t(std::int8_t(st.place_byte));
        e.s.special = 0;
        e.w = e.h = 4;
      } else {
        e.w = e.h = 2;
      }
      a.list.push_back(e);
    }
    for (std::size_t k = 0; k < sec.specials.size(); ++k) {
      const SpecialPlace& p = a.u->places_a[std::size_t(sec.specials[k])];
      std::int16_t f = 0;
      if (known(a, r16(p.raw, 4)) & 2) f = 2;
      if (!shown) continue;
      ViewEntry e;
      e.s.sector = std::int16_t(sec.index);
      e.s.special = std::int16_t(k);
      e.w = e.h = 4;
      e.colour = colour;
      (void)f;
      a.list.push_back(e);
    }
  }
  place_selection(a);
  measure(a);
}

// the position of a list entry (0x4d05f)
bool entry_place(const Astro& a, const ViewEntry& e, std::int32_t& x, std::int32_t& y, std::int32_t& z) {
  if (e.s.system != -1) {
    if (const StarSystem* st = system_of(a, e.s)) { x = st->x; y = st->y; z = st->z; return true; }
  } else if (e.s.special != -1) {
    if (const SpecialPlace* p = special_of(a, e.s)) { x = p->x; y = p->y; z = p->z; return true; }
  } else if (e.s.thing != -1) {
    if (const SpaceThing* t = thing_of(a, e.s)) { x = t->x; y = t->y; z = t->z; return true; }
  }
  return false;
}

// 0x52454: grids in three planes of an nx x ny x nz box of `step` from (x0, y0, z0)
void draw_grid(sprite::Canvas& c, const Projection& p, int planes, int nx, int ny, int nz, int step, int x0, int y0, int z0) {
  struct P { std::int32_t x, y, z; };
  std::vector<P> pts;
  const std::int32_t zfar = std::uint16_t(nz * step + z0);
  auto group = [&](int n, auto first, auto second) {
    const std::size_t at = pts.size();
    pts.resize(at + std::size_t(2 * (n + 1)));
    for (int j = 0; j <= n; ++j) {
      pts[at + std::size_t(j)] = first(j);
      pts[at + std::size_t(n + 1 + j)] = second(j);
    }
    return at;
  };
  const std::size_t g1 = group(ny, [&](int j) { return P{x0, y0 + j * step, zfar}; },
                               [&](int j) { return P{std::uint16_t(x0 + nx * step), y0 + j * step, zfar}; });
  const std::size_t g2 = group(nx, [&](int j) { return P{x0 + j * step, y0, zfar}; },
                               [&](int j) { return P{x0 + j * step, std::uint16_t(y0 + ny * step), zfar}; });
  const std::size_t g3 = group(ny, [&](int j) { return P{x0, y0 + j * step, z0}; },
                               [&](int j) { return P{x0, y0 + j * step, std::uint16_t(z0 + nz * step)}; });
  const std::size_t g4 = group(nz, [&](int j) { return P{x0, y0, z0 + j * step}; },
                               [&](int j) { return P{x0, std::uint16_t(y0 + ny * step), z0 + j * step}; });
  const std::size_t g5 = group(nz, [&](int j) { return P{x0, y0, z0 + j * step}; },
                               [&](int j) { return P{std::uint16_t(x0 + nx * step), y0, z0 + j * step}; });
  const std::size_t g6 = group(nx, [&](int j) { return P{x0 + j * step, y0, z0}; },
                               [&](int j) { return P{x0 + j * step, y0, std::uint16_t(z0 + nz * step)}; });
  std::vector<std::array<int, 2>> s(pts.size());
  for (std::size_t k = 0; k < pts.size(); ++k) s[k] = p.point(pts[k].x, pts[k].y, pts[k].z);
  auto lines = [&](std::size_t start, int n) {
    const std::size_t half = std::size_t(n + 1);
    for (std::size_t j = 0; j < half; ++j)
      draw_line(c, s[start + j][0], s[start + j][1], s[start + j + half][0], s[start + j + half][1], 0x86);
  };
  if (planes & 1) { lines(g3, ny); lines(g4, nz); }
  if (planes & 2) { lines(g1, ny); lines(g2, nx); }
  if (planes & 4) { lines(g5, nz); lines(g6, nx); }
}

void blit_centred(sprite::Canvas& c, const Astro& a, int pic, int x, int y) {  // 0x329bc
  if (pic < 0 || std::size_t(pic) >= a.pics.size()) return;
  const IndexedBitmap& b = a.pics[std::size_t(pic)];
  away::blit(c, b, x - b.width / 2, y - b.height / 2);
}
void blit(sprite::Canvas& c, const Astro& a, int pic, int x, int y) {  // 0x32b99
  if (pic >= 0 && std::size_t(pic) < a.pics.size()) away::blit(c, a.pics[std::size_t(pic)], x, y);
}

// 0x4a388: the selected sector's cube and its coordinates
void draw_selected_cube(sprite::Canvas& c, const Astro& a, const Projection& p, const AstroFonts& f) {
  const int X = std::int16_t(a.sx * 20), Y = std::int16_t(a.sy * 20), Z = std::int16_t(a.sz * 20);
  const std::array<std::array<int, 2>, 8> q = {p.point(X, Y, Z), p.point(X + 20, Y, Z), p.point(X + 20, Y + 20, Z),
                                               p.point(X, Y + 20, Z), p.point(X, Y, Z + 20), p.point(X + 20, Y, Z + 20),
                                               p.point(X + 20, Y + 20, Z + 20), p.point(X, Y + 20, Z + 20)};
  int maxx = 0, maxy = 0;
  for (const auto& v : q) { maxx = std::max(maxx, v[0]); maxy = std::max(maxy, v[1]); }
  maxx += 2;
  maxy += 2;
  static constexpr int kEdges[12][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {4, 5}, {5, 6}, {6, 7}, {7, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
  for (const auto& e : kEdges) draw_line(c, q[std::size_t(e[0])][0], q[std::size_t(e[0])][1], q[std::size_t(e[1])][0], q[std::size_t(e[1])][1], 0x8a);
  if (maxx > 0x16b) maxx = 0x16b;
  text(c, f.f0, maxx, maxy, std::string(1, char('0' + a.sx)), 0xd3);
  text(c, f.f0, maxx + 8, maxy, std::string(1, char('0' + a.sy)), 0xcf);
  text(c, f.f0, maxx + 16, maxy, std::string(1, char('0' + a.sz)), 0xc7);
}

// 0x4aa60: the ship, a line to the selection and how far it is
void draw_ship_line(sprite::Canvas& c, const Astro& a, const Projection& p, const AstroFonts& f) {
  if (!a.state) return;
  const auto ship = p.point(r32(*a.state, 0x14), r32(*a.state, 0x18), r32(*a.state, 0x1c));
  const auto to = p.point(a.lx + a.sx * 20, a.ly + a.sy * 20, a.lz + a.sz * 20);
  draw_line(c, ship[0], ship[1], to[0], to[1], 0x90);
  const double ly = std::trunc(a.distance * 1000.0) / 1000.0;  // 0xb6dca: the original chops
  char buf[64];
  std::snprintf(buf, sizeof buf, "%.3f LY", ly);
  const int dx = ship[0] - to[0], dy = ship[1] - to[1];
  const int mx = (to[0] + ship[0]) / 2, my = (to[1] + ship[1]) / 2;
  if (dx * dy > 0) text(c, f.f0, mx - width(f.f0, buf) - 4, my, buf, 0x90);
  else text(c, f.f0, mx + 4, my + 8, buf, 0x90);
  if (r32(*a.state, 0xc) == 0) blit_centred(c, a, 91, ship[0], ship[1]);
}

// 0x4d05f: the galaxy
void draw_galaxy(sprite::Canvas& c, Astro& a, const AstroFonts& f) {
  Projection p;
  p.set(a.angle_a, a.angle_b, 80, 80, 80, 0xc2, 0xb8, 0x780);
  if (!(a.display & 2)) {
    // 0x4cecc (the sectors without their stars): not native yet
  } else {
    if (a.display & 1) draw_grid(c, p, 7, 8, 8, 8, 0x14, 0, 0, 0);
    for (ViewEntry& e : a.list) {
      std::int32_t x = 0, y = 0, z = 0;
      if (!entry_place(a, e, x, y, z)) continue;
      const auto s = p.point(x, y, z);
      e.x = std::int16_t(s[0]);
      e.y = std::int16_t(s[1]);
      const int kind = kind_of(a, e.s);
      if (kind != -1 && (kind & 0x90) == 0x90) continue;  // (game objects: not native yet)
      const std::uint8_t col = std::uint8_t(e.colour);
      if (!(e.flags & 4)) {
        if ((e.flags & 1) && (a.display & 4)) {
          put(c, e.x, e.y - 1, col);
          put(c, e.x - 1, e.y, col);
          put(c, e.x, e.y, col);
          put(c, e.x + 1, e.y, col);
          put(c, e.x, e.y + 1, col);
        } else {
          put(c, e.x, e.y, col);
        }
      } else if (!(a.display & 8)) {
        put(c, e.x, e.y, col);
      } else {
        for (int dy = -1; dy <= 1; ++dy)
          for (int dx = -1; dx <= 1; ++dx)
            if (dx || dy) put(c, e.x + dx, e.y + dy, 0x8d);
      }
    }
    if (a.display & 1) draw_selected_cube(c, a, p, f);
    draw_ship_line(c, a, p, f);
  }
}

// 0x49335: the info panel (SEE INFO)
void draw_info(sprite::Canvas& c, const Astro& a, const AstroFonts& f) {
  fill(c, 399, 0x62, 0x275, 0x161, 0x80);
  std::string title;
  std::vector<std::string> lines;
  const int kind = kind_of(a, a.sel);
  if (kind == -1 && a.view == 0 && a.sel.sector >= 0) {
    const Sector& s = a.u->sectors[std::size_t(a.sel.sector)];
    title = "Sector " + a.u->sector_name(a.sel.sector);
    static const char* kText[5] = {"This sector is aligned with the Federation.", "This sector is aligned with the Romulans.",
                                   "This sector is in the neutral zone.", "This sector is in the Z'Tarnis Nebula.",
                                   "This sector is nonaligned."};
    std::string t = s.alignment >= 0 && s.alignment < 5 ? kText[s.alignment] : "";
    if (!s.text.empty()) t += "  " + s.text;
    if (f.f2) lines = away::wrap(*f.f2, t, 0xe7);
  }
  text(c, f.f2, 399, 0x62, title);
  int y = 0x62 + 0x24;
  for (const std::string& l : lines) {
    if (l == "\x02") break;
    text(c, f.f2, 399, y, l);
    y += 0x12;
  }
}

void draw_panel(sprite::Canvas& c, Astro& a, const AstroFonts& f) {
  // 0x4d80b: the title, the view, the angles
  fill(c, 10, 0x13, 0x183, 0x155, 0x80);
  fill(c, 0x61, 0, 0x183, 0x12, 0x80);
  char buf[96];
  std::string name = a.u->sector_name(a.sel.sector);
  for (char& ch : name) ch = char(std::toupper(static_cast<unsigned char>(ch)));  // 0x167ea
  std::snprintf(buf, sizeof buf, "%s %d-%d-%d", name.c_str(), a.sx, a.sy, a.sz);
  text(c, f.f4, 0x65, 1, buf);
  fill(c, 0x29, 0x158, 0x43, 0x16b, 0x80);
  std::snprintf(buf, sizeof buf, "@E: %03d", a.angle_b);
  text(c, f.f4, 0x10, 0x158, buf);
  fill(c, 0x165, 0x158, 0x17f, 0x16b, 0x80);
  std::snprintf(buf, sizeof buf, "@A: %03d", a.angle_a);
  text(c, f.f4, 0x145, 0x158, buf);
  if (a.view == 0) draw_galaxy(c, a, f);
  // 0x4df8b: the selection's coordinates; 0x4e115: the ship's
  fill(c, 0xc1, 0x19d, 0x119, 0x1b2, 0x80);
  const std::array<int, 3> sel = a.view == 0 ? std::array<int, 3>{a.sx, a.sy, a.sz} : std::array<int, 3>{a.lx, a.ly, a.lz};
  for (int k = 0; k < 3; ++k) {
    std::snprintf(buf, sizeof buf, "%02d", sel[std::size_t(k)]);
    text(c, f.f2, 0xc5 + 0x20 * k, 0x1a1, buf);
  }
  fill(c, 0x13b, 0x19d, 0x193, 0x1b2, 0x80);
  if (a.state) {
    const std::int32_t px = r32(*a.state, 0x14), py = r32(*a.state, 0x18), pz = r32(*a.state, 0x1c);
    const std::array<int, 3> ship = a.view == 0 ? std::array<int, 3>{px / 20, py / 20, pz / 20} : std::array<int, 3>{px % 20, py % 20, pz % 20};
    for (int k = 0; k < 3; ++k) {
      std::snprintf(buf, sizeof buf, "%02d", ship[std::size_t(k)]);
      text(c, f.f2, 0x13e + 0x20 * k, 0x1a1, buf);
    }
  }
  // the buttons (0x47639): the five arrows, the three views, the coordinates' arrows, the rooms
  static constexpr int kArrows[5][3] = {{9, 374, 10}, {9, 445, 12}, {9, 374, 16}, {80, 374, 14}, {37, 402, 18}};
  for (const auto& k : kArrows) blit(c, a, k[2], k[0], k[1]);
  for (int k = 0; k < 3; ++k) blit(c, a, a.view == k ? 2 * k + 1 : 2 * k, 0x7c, 0x178 + 0x20 * k);
  for (int k = 0; k < 3; ++k) {
    blit(c, a, 6, 0xbf + 0x20 * k, 0x174);
    blit(c, a, 8, 0xbf + 0x20 * k, 0x1bd);
  }
  blit(c, a, 0x14, 0x1ea, 0x171);
  blit(c, a, 0x16, 0x1ea, 0x191);
  blit(c, a, 0x18, 0x1ea, 0x1b0);
  if (a.info_tab == 0) {  // 0x4465e
    blit(c, a, 69, 0x180, 0x18);
    fill(c, 0x187, 0x5b, 0x27d, 0x168, 0x80);
    draw_info(c, a, f);
  }
}

}  // namespace

void Projection::set(int a, int b, std::int32_t x, std::int32_t y, std::int32_t z, int screen_x, int screen_y, std::int32_t dist) {
  // 0x53df1 / 0x5b20c: angles to 1/0x4000 of a turn; the third angle is 0
  const int ua = int(std::uint16_t((a << 14) / 0x168)), ub = int(std::uint16_t((b << 14) / 0x168));
  float sa, ca, sb, cb, sc, cc;
  sin_cos(ua, sa, ca);
  sin_cos(ub, sb, cb);
  sin_cos(0, sc, cc);
  const float l1c = sb * sa, l20 = sb * ca;
  m[0] = float(double(l1c) * sc + double(ca) * cc);
  m[1] = cb * sc;
  m[2] = float(double(l20) * sc - double(sa) * cc);
  m[3] = float(double(l1c) * cc - double(ca) * sc);
  m[4] = cb * cc;
  m[5] = float(double(sa) * sc + double(l20) * cc);
  m[6] = cb * sa;
  m[7] = -sb;
  m[8] = cb * ca;
  cx = x;
  cy = y;
  cz = z;
  sx = screen_x;
  sy = screen_y;
  distance = dist;
}

std::array<int, 2> Projection::point(std::int32_t x, std::int32_t y, std::int32_t z, float& depth) const {
  // 0x53f9c / 0x5b3ec / 0x540be
  const float vx = float((std::int16_t(x) - cx) * 0x20), vy = float((cy - std::int16_t(y)) * 0x20), vz = float((std::int16_t(z) - cz) * 0x20);
  const float ox = float(double(vz) * m[6] + double(vx) * m[0] + double(vy) * m[3]);
  const float oy = float(double(vz) * m[7] + double(vx) * m[1] + double(vy) * m[4]);
  const float oz = float(double(vz) * m[8] + double(vx) * m[2] + double(vy) * m[5]);
  depth = oz;
  const float focal = 80.0f * 32.0f;
  const float d = float(double(float(distance)) * 32.0 + focal + oz);
  const long double px = (long double)focal * ox / d, py = (long double)focal * oy / d;
  return {sx + int(std::int16_t(std::int32_t(px))), sy + int(std::int16_t(std::int32_t(py)))};  // chopped (0xb6dca)
}

std::array<int, 2> Projection::point(std::int32_t x, std::int32_t y, std::int32_t z) const {
  float d;
  return point(x, y, z, d);
}

void draw_line(sprite::Canvas& c, int x0, int y0, int x1, int y1, std::uint8_t colour) {
  // 0x34e62 / 0x34ef4
  auto in = [](int x, int y) { return std::int16_t(x) >= 0 && std::int16_t(x) <= 639 && std::int16_t(y) >= 0 && std::int16_t(y) <= 479; };
  if (!in(x0, y0) || !in(x1, y1)) return;
  if (y1 < y0) { std::swap(x0, x1); std::swap(y0, y1); }
  auto plot = [&](int x, int y) { c.pixels[std::size_t(y) * 640 + std::size_t(x)] = colour; };
  if (y1 == y0) {
    for (int x = std::min(x0, x1); x <= std::max(x0, x1); ++x) plot(x, y0);
    return;
  }
  if (x0 == x1) {
    for (int y = y0; y <= y1; ++y) plot(x0, y);
    return;
  }
  int step = 1, dx = x1 - x0;
  if (dx <= 0) { dx = -dx; step = -1; }
  const int dy = y1 - y0;
  int x = x0, y = y0;
  if (dx >= dy) {
    int e = 2 * dy - dx;
    for (int n = dx; n >= 0; --n) {
      plot(x, y);
      if (e >= 0) { ++y; e -= 2 * dx; }
      x += step;
      e += 2 * dy;
    }
  } else {
    int e = 2 * dx - dy;
    for (int n = dy; n >= 0; --n) {
      plot(x, y);
      if (e >= 0) { x += step; e -= 2 * dy; }
      ++y;
      e += 2 * dx;
    }
  }
}

bool open_astro(Astro& a, const Universe& u, std::vector<std::uint8_t>& state, const std::vector<std::uint8_t>& background,
                const std::vector<IndexedBitmap>& pics, int clock) {
  a = Astro{};
  if (state.size() < 0x1d00 || pics.size() < 0x60) return false;
  a.u = &u;
  a.state = &state;
  a.pics = pics;
  a.screen.width = 640;
  a.screen.height = 480;
  a.screen.pixels = background;
  // 0x4828f: the view's state; a fresh one (+0x2102d4 set) starts turning, galaxy view, grid and stars
  if (state[at(0x2102d4)]) {
    a.turning = true;
    a.view = 0;
    a.speed = 500;
    a.speed_alt = 10;
    a.angle_a = 6;
    a.angle_b = 3;
    a.known_filter = 0;
    a.kinds = 0x1f;
    a.display = 3;
  } else {
    a.turning = state[at(0x2102d2)] != 0;
    a.view = state[at(0x21025b)];
    a.speed = r32(state, at(0x21025c));
    a.speed_alt = r32(state, at(0x210260));
    a.angle_a = r16(state, at(0x2102bc));
    a.angle_b = r16(state, at(0x2102be));
    a.known_filter = std::uint16_t(r16(state, at(0x2102cc)));
    a.kinds = std::uint16_t(r16(state, at(0x2102ce)));
    a.display = std::uint16_t(r16(state, at(0x2102d0)));
  }
  a.turn_clock = clock;
  a.turn_start_b = a.angle_b;
  a.turn_start_a = a.angle_a;
  a.turn_dir_a = -3;
  a.turn_dir_b = 0;
  // the selection: the ship's chosen place (+0x5c..+0x66)
  a.sel = Selection{};
  a.sel.sector = r16(state, 0x5c);
  a.sel.system = r16(state, 0x5e);
  a.sel.planet = r16(state, 0x60);
  a.sel.moon = r16(state, 0x62);
  a.sel.special = r16(state, 0x64);
  a.sel.thing = r16(state, 0x66);
  if (a.sel.sector < 0 || a.sel.sector >= 0x200) a.sel.sector = std::int16_t(sector_index(r32(state, 0x14) / 20, r32(state, 0x18) / 20, r32(state, 0x1c) / 20));
  a.view = 0;  // (the sector and system views are not native yet)
  build_galaxy_list(a);
  a.open = true;
  return true;
}

void astro_tick(Astro& a, int clock) {
  if (!a.open || !a.turning) return;
  // 0x437d3: the view turns 1 degree every 0x13 ticks
  const int n = ((clock - a.turn_clock) / 0x13) % 0x168;
  if (a.turn_dir_b != 0) {
    int v = a.turn_start_b + (a.turn_dir_b < 1 ? -n : n);
    if (v < 0) v += 0x168; else if (v > 0x167) v -= 0x168;
    a.angle_b = v;
  }
  if (a.turn_dir_a != 0) {
    int v = a.turn_start_a + (a.turn_dir_a < 1 ? -n : n);
    if (v < 0) v += 0x168; else if (v > 0x167) v -= 0x168;
    a.angle_a = v;
  }
}

void draw_astro(sprite::Canvas& out, Astro& a, const AstroFonts& fonts) {
  if (!a.open) return;
  draw_panel(a.screen, a, fonts);
  out.pixels = a.screen.pixels;
}

int astro_press(Astro& a, int x, int y, int clock) {
  (void)clock;
  if (!a.open) return 0;
  auto in = [&](int x0, int y0, int x1, int y1) { return x >= x0 && x <= x1 && y >= y0 && y <= y1; };
  if (in(0x1ea, 0x171, 0x260, 0x191)) return 1;
  if (in(0x1ea, 0x191, 0x260, 0x1b0)) return 2;
  if (in(0x1ea, 0x1b0, 0x260, 0x1d4)) return 3;
  return 0;
}

void close_astro(Astro& a) {
  if (!a.open || !a.state) return;
  std::vector<std::uint8_t>& s = *a.state;
  s[at(0x2102d4)] = 0;
  s[at(0x2102d2)] = a.turning ? 1 : 0;
  s[at(0x21025b)] = std::uint8_t(a.view);
  w32(s, at(0x21025c), a.speed);
  w32(s, at(0x210260), a.speed_alt);
  w16(s, at(0x2102bc), std::int16_t(a.angle_a));
  w16(s, at(0x2102be), std::int16_t(a.angle_b));
  w16(s, at(0x2102cc), std::int16_t(a.known_filter));
  w16(s, at(0x2102ce), std::int16_t(a.kinds));
  w16(s, at(0x2102d0), std::int16_t(a.display));
  a.open = false;
}

}  // namespace afu::astro
