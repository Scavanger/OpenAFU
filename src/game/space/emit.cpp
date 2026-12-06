// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/emit.h"

#include <vector>

#include "afu/space/math3d.h"

namespace afu::space {

std::int32_t light_level(Mem& m, const float* normal) {
  const std::int32_t count = std::int32_t(m.r32(m.g(0x23707c)));
  if (count == 0) return 0x10000;
  std::vector<Light> lights(count > 0 && count < 256 ? std::size_t(count) : 0);
  for (std::size_t i = 0; i < lights.size(); ++i) m.rfv(m.g(0x236f64) + 0x1c * std::uint32_t(i) + 0x10, lights[i].direction, 3);
  return space::light_level(normal, lights.data(), std::int32_t(lights.size()), m.rf(m.g(0x237088)));
}

std::int32_t fog_level(Mem& m, float distance) {
  const float near = m.rf(m.g(0x2369a4));
  if (!(double(distance) > double(near))) return 0;
  if (!(double(distance) < double(m.rf(m.g(0x2369b0))))) return 0x10000;
  const double f = (double(distance) - double(near)) * double(m.rf(m.g(0x2369ac)));
  return truncate_to_int(f * 65536.0);  // 0x102283
}

namespace {

constexpr std::uint32_t kListA = 0x26184c;  // screen corners, 0x1c bytes: sx sy depth fog shade u v
constexpr std::uint32_t kListB = 0x261dc4;  // view corners, 0x10 bytes: x y z clip
constexpr std::uint32_t kVerts = 0x2132fc;

struct Emitter {
  Mem& m;
  EmitHost& host;
  std::uint32_t rec = 0, a = 0, b = 0;

  void bump(std::uint32_t original) { m.w32(m.g(original), m.r32(m.g(original)) + 1); }

  std::uint32_t vertex_of(std::int32_t idx) { return m.g(kVerts) + std::uint32_t(idx * 0x1c); }

  // One corner: its view position and clip code (list B), its screen position (list A).
  std::int32_t corner() {
    const std::int32_t idx = std::int16_t(m.r16(rec));
    rec += 2;
    const std::uint32_t v = vertex_of(idx);
    for (int k = 0; k < 3; ++k) m.w32(b + 4 * std::uint32_t(k), m.r32(v + 0xc + 4 * std::uint32_t(k)));
    const std::uint32_t clip = m.r32(v + 0x18);
    m.w32(m.g(0x2369bc), m.r32(m.g(0x2369bc)) | clip);
    m.w32(m.g(0x2369c0), m.r32(m.g(0x2369c0)) & clip);
    m.w32(b + 0xc, clip);
    for (int k = 0; k < 3; ++k) m.w32(a + 4 * std::uint32_t(k), m.r32(v + 4 * std::uint32_t(k)));
    return idx;
  }
  void next() {
    a += 0x1c;
    b += 0x10;
  }
  float view_distance(std::uint32_t at) {
    float p[3];
    m.rfv(at, p, 3);
    return length(p);
  }
  void tex(std::int32_t idx, std::uint32_t w1, std::uint32_t h1) {
    const std::uint32_t tc = m.r32(m.g(0x2369ec)) + std::uint32_t(idx * 8);
    m.w32(a + 0x14, m.r32(tc) * w1);
    m.w32(a + 0x18, m.r32(tc + 4) * h1);
  }
  std::int32_t vertex_light(std::int32_t idx) {
    float n[3];
    m.rfv(m.r32(m.g(0x2369cc)) + std::uint32_t(idx * 0xc), n, 3);
    return light_level(m, n);
  }
};

}  // namespace

void emit_polygons(Mem& m, EmitHost& host, std::uint32_t mesh) {
  Emitter e{m, host};
  std::uint32_t vis = m.g(0x2355dc);
  std::uint32_t normal = m.r32(m.g(0x2369d4));
  e.rec = m.r32(mesh + 0x1c);
  std::uint32_t left = m.r32(mesh + 4);
  const std::uint32_t type = m.r32(mesh + 8);
  const std::uint32_t corners = type + 1;
  const std::uint32_t rec_size = (type + 2) * 2;
  std::uint32_t colour = 0;  // (a stack slot of the original; kept from face to face)
  while (left-- != 0) {
    const std::int8_t v = std::int8_t(m.r8(vis++));
    if (v == 0) {
      e.bump(0x2369c8);
      e.rec += rec_size;
      normal += 0xc;
      continue;
    }
    const std::uint32_t mat = m.r32(m.g(0x236988)) + (m.r16(e.rec) & 0x7fffu) * 0x24;
    std::uint32_t style = m.r32(mat + 8);
    std::uint32_t kind = style & 0x1f;
    const std::uint32_t hi = style & ~0x1fu;
    e.rec += 2;
    std::uint32_t flags = m.r32(m.g(0x2369dc)) | style;
    if (v == 2) flags |= 0x200;
    const std::uint32_t texture = (flags & 0x400) ? 0 : m.r32(mat + 4);
    m.w32(m.g(0x2369c0), 0xffffffff);
    m.w32(m.g(0x2369bc), 0);
    e.a = m.g(kListA);
    e.b = m.g(kListB);
    float nn[3];
    auto face_light = [&]() {
      float n[3];
      m.rfv(normal, n, 3);
      if (v == 2)
        for (float& x : n) x = -x;
      return light_level(m, n);
    };
    enum { Kind1, Kind3, Flat, FlatHi, After } go;
    switch (kind) {
      case 0: go = Flat; break;
      case 1: go = Kind1; break;
      case 2:
        if (flags & 0x2000) {
          style = hi | 1;
          kind = 1;
        }
        go = Kind1;
        break;
      case 3: go = Kind3; break;
      case 4: {
        const std::uint32_t t = m.r32(m.g(0x2369d8));
        if (!t) { go = FlatHi; break; }
        colour = t;
        for (std::uint32_t k = 0; k < corners; ++k) {
          const std::int32_t idx = e.corner();
          m.w32(e.a + 0x10, std::uint32_t(std::int32_t(std::int16_t(m.r16(m.r32(m.g(0x2369e0)) + std::uint32_t(idx * 2)))) << 16));
          e.next();
        }
        go = After;
        break;
      }
      default: go = After; break;
    }
    if (go == Kind1) {
      const std::uint32_t t = m.r32(mat + 0xc);
      m.w32(m.g(0x2369e8), t);
      if (t == 0 || (flags & 0x1000)) {
        style = hi | 3;
        go = Kind3;
      } else {
        colour = t;
        const std::uint32_t w1 = m.r32(t + 0xc) - 1, h1 = m.r32(t + 0x10) - 1;
        if (flags & 0x100) {
          const bool fixed = flags & 0x4000;
          for (std::uint32_t k = 0; k < corners; ++k) {
            const std::int32_t idx = e.corner();
            if (!fixed) m.w32(e.a + 0xc, std::uint32_t(fog_level(m, e.view_distance(e.b))));
            e.tex(idx, w1, h1);
            e.next();
          }
          style = hi | (kind + (fixed ? 9 : 7));
        } else {
          const bool face = flags & 0x200;
          const bool fixed = flags & 0x4000;
          const std::int32_t light = face ? face_light() : 0;
          for (std::uint32_t k = 0; k < corners; ++k) {
            const std::int32_t idx = e.corner();
            if (!fixed) m.w32(e.a + 0xc, std::uint32_t(fog_level(m, e.view_distance(e.b))));
            e.tex(idx, w1, h1);
            m.w32(e.a + 0x10, std::uint32_t(face ? light : e.vertex_light(idx)));
            e.next();
          }
          if (fixed) style = hi | (kind + 4);
        }
        go = After;
      }
    }
    if (go == Kind3) {
      if (flags & 0xb00) {
        go = FlatHi;
      } else {
        colour = m.r32(mat);
        const bool fixed = flags & 0x4000;
        for (std::uint32_t k = 0; k < corners; ++k) {
          const std::int32_t idx = e.corner();
          if (!fixed) m.w32(e.a + 0xc, std::uint32_t(fog_level(m, e.view_distance(e.b))));
          m.w32(e.a + 0x10, std::uint32_t(e.vertex_light(idx)));
          e.next();
        }
        if (fixed) style = hi | 7;
        go = After;
      }
    }
    if (go == FlatHi) {
      style = hi;
      go = Flat;
    }
    if (go == Flat) {
      auto first_fog = [&]() {
        return fog_level(m, e.view_distance(e.vertex_of(std::int16_t(m.r16(e.rec))) + 0xc));
      };
      if (flags & 0x100) {
        if (flags & 0x4000) colour = m.r32(mat);
        else {
          const std::int32_t fog = first_fog();
          colour = host.fog_colour(fog, m.r32(mat));
        }
      } else {
        if (v == 2) {
          m.rfv(normal, nn, 3);
          for (float& x : nn) x = -x;
        }
        const std::uint32_t c = host.shade_colour(normal, v == 2, nn, m.r32(mat));
        if (flags & 0x4000) colour = c;
        else {
          const std::int32_t fog = first_fog();
          colour = host.fog_colour(fog, c);
        }
      }
      for (std::uint32_t k = 0; k < corners; ++k) {
        e.corner();
        e.next();
      }
    }
    // All corners beyond one edge of the view: nothing to draw.
    if (m.r32(m.g(0x2369c0)) & 0x1f) {
      e.bump(0x2369c4);
      normal += 0xc;
      continue;
    }
    for (int k = 0; k < 7; ++k) m.w32(e.a + 4 * std::uint32_t(k), m.r32(m.g(kListA) + 4 * std::uint32_t(k)));
    std::uint32_t list = m.g(kListA);
    std::int32_t count = std::int32_t(corners);
    if (m.r32(m.g(0x2369bc)) != 0) {
      for (int k = 0; k < 4; ++k) m.w32(e.b + 4 * std::uint32_t(k), m.r32(m.g(kListB) + 4 * std::uint32_t(k)));
      list = host.clip(style, count);
      if (!list) {
        e.bump(0x2369c4);
        normal += 0xc;
        continue;
      }
    }
    host.prepare(list, count);
    host.draw(flags & 0x8000, list, colour, style, count, texture);
    normal += 0xc;
  }
}

}  // namespace afu::space
