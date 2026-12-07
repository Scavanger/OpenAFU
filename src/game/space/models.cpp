// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/models.h"
#include "afu/space/decode.h"
#include "afu/space/sound.h"

#include "afu/space/ai.h"
#include "afu/space/fx.h"
#include "afu/space/release.h"
#include "afu/space/submesh_program.h"

namespace afu::space {

namespace {

void str_copy(Mem& m, std::uint32_t to, std::uint32_t from) {
  std::uint8_t c;
  do {
    c = m.r8(from++);
    m.w8(to++, c);
  } while (c != 0);
}

void str_append(Mem& m, std::uint32_t to, std::uint32_t from) {
  while (m.r8(to) != 0) ++to;
  str_copy(m, to, from);
}

bool str_same(Mem& m, std::uint32_t a, std::uint32_t b) {
  for (;; ++a, ++b) {
    const std::uint8_t x = m.r8(a), y = m.r8(b);
    if (x != y) return false;
    if (x == 0) return true;
  }
}

}  // namespace

std::uint32_t load_model(Mem& m, Fallback& fallback, std::uint32_t esp, std::uint32_t name) {
  for (std::uint32_t e = m.r32(m.g(0x2369a8)); e != 0; e = m.r32(e + 0x58))
    if (str_same(m, e, name)) {
      m.w32(e + 0x50, m.r32(e + 0x50) + 1);
      return m.r32(e + 0x54);
    }
  const std::uint32_t base = esp - 0xbc, path = base, text = base + 0x50, scale = base + 0xa0, word = base + 0xa4,
                      size = base + 0xa8;
  auto tail = [&](std::uint32_t last) {
    fallback.call(0x9a744, {m.g(last)});
    fallback.call(0x9a660, {});
    fallback.call(0x9a744, {m.g(0x101d84)});
    fallback.call(0x9a778, {});
    fallback.call(0x9a6a0, {});
  };
  str_copy(m, path, m.g(0x16cb24));  // "OBJECT\"
  str_append(m, path, name);
  std::uint32_t file = fallback.call(0x9a7ed, {path, m.g(0x101d38)});
  m.w32(base + 0xa4, file);
  if (file == 0) {
    str_copy(m, path, name);
    file = fallback.call(0x9a7ed, {path, m.g(0x101d38)});
    m.w32(base + 0xa4, file);
  }
  if (m.r32(base + 0xa4) == 0) {
    fallback.call(0x9a767, {});
    fallback.call(0x9a5b8, {text, m.g(0x101d4c), path});
    fallback.call(0x9a744, {text});
    tail(0x101e34);
  }
  fallback.call(0x9a9ce, {size, 4});
  const std::uint32_t model = fallback.call(0x9a789, {m.r32(size)});
  if (model == 0) {
    fallback.call(0x9a8fb, {});
    fallback.call(0x9a767, {});
    fallback.call(0x9a5b8, {text, m.g(0x101e54), path});
    fallback.call(0x9a744, {text});
    tail(0x101e74);
  }
  m.w32(word, 0);
  fallback.call(0x9a9ce, {word, 2});
  if (m.r32(word) != 0x6e) {
    fallback.call(0x9a8fb, {});
    const float f = float(double(std::int32_t(m.r32(word))) * m.rd(m.g(0x101fd7)));
    m.wf(scale, f);
    fallback.call(0x9a767, {});
    fallback.call(0x9a5dd, {text, m.g(0x101e94), m.r32(scale)});
    fallback.call(0x9a744, {text});
    fallback.call(0x9a5dd, {text, m.g(0x101ebc), 0x3f8ccccd});
    fallback.call(0x9a744, {text});
    tail(0x101ee0);
  }
  static const std::uint32_t kLimits[2][3] = {{0x101f00, 0x101f24, 0x101f4c}, {0x101f6c, 0x101f90, 0x101fb8}};
  for (const auto& l : kLimits) {  // vertices, then surfaces: at most 5000
    m.w32(word, 0);
    fallback.call(0x9a9ce, {word, 2});
    if (std::int32_t(m.r32(word)) > 0x1388) {
      fallback.call(0x9a8fb, {});
      fallback.call(0x9a767, {});
      fallback.call(0x9a607, {text, m.g(l[0]), m.r32(word)});
      fallback.call(0x9a744, {text});
      fallback.call(0x9a607, {text, m.g(l[1]), 0x1388});
      fallback.call(0x9a744, {text});
      tail(l[2]);
    }
  }
  fallback.call(0x9aae3, {0x1e, 0});
  fallback.call(0x9a9ce, {model, m.r32(size)});
  fallback.call(0x9a8fb, {});
  // 0xba9f4: the cache entry.
  const std::uint32_t entry = fallback.call(0x9a789, {0x5c});
  if (entry != 0) {
    str_copy(m, entry, name);
    m.w32(entry + 0x50, 0);
    m.w32(entry + 0x54, model);
    m.w32(entry + 0x58, m.r32(m.g(0x2369a8)));
    m.w32(m.g(0x2369a8), entry);
  }
  m.w32(model + 8, m.r32(model + 8) + model);
  m.w32(model, 0);
  const std::uint32_t prog = m.r32(model + 0x28) + model;
  std::int32_t n = std::int32_t(m.r32(model + 4));
  m.w32(model + 0x28, prog);
  if (n < 0) {
    for (std::uint32_t k = 0; k < 4; ++k) m.w32(prog + 4 * k, m.r32(prog + 4 * k) + model);
    n = -n;
  }
  m.w32(word, 0);
  std::uint32_t s = m.r32(model + 8);
  for (std::int32_t i = 0; i < n; ++i, s += 0x2c) {
    m.w32(s + 0xc, m.r32(s + 0xc) + model);
    for (std::uint32_t o = 0x10; o <= 0x28; o += 4)
      if (m.r32(s + o) != 0) m.w32(s + o, m.r32(s + o) + model);
    m.w32(word, std::uint32_t(i + 1));
  }
  if (std::int32_t(m.r32(model + 4)) < 0) {
    const std::uint32_t p = m.r32(model + 0x28);
    const std::uint32_t count = std::uint32_t(-std::int32_t(m.r32(model + 4)));
    const std::uint32_t at = m.r32(p);
    for (std::uint32_t k = 0; k < count; ++k) m.w8(at + k, 0);
    run_submesh_program(m, p, false);  // 0xc7d84(p, 0)
  }
  return model;
}

std::uint32_t create_entity(Mem& m, Fallback& fallback, std::uint32_t esp, std::uint32_t name) {
  const std::uint32_t ebp = esp - 0x10, mtl = ebp - 0x1c, obj = ebp - 0x2c;
  if (str_same(m, name, m.g(0xfccda))) {  // "bboard"
    fallback.call(0x27eac, {m.g(0xfcce1)});  // "base_name\n"
    m.w8(name, std::uint8_t(m.r8(m.g(0x2113c0)) + 0x61));
    m.w32(m.g(0x2113c0), m.r32(m.g(0x2113c0)) + 1);
  }
  str_copy(m, mtl, name);
  str_copy(m, obj, name);
  str_append(m, mtl, m.g(0xfccec));  // ".mtl"
  str_append(m, obj, m.g(0xfccf1));  // ".3dv"
  const std::uint32_t e = fallback.call(0x276ec, {0xb4, m.g(0xfcd0b), m.g(0xfccf6), 0x48a});
  if (e == 0) {
    fallback.call(0x27eac, {m.g(0xfcd2a), m.g(0xfcd11)});
    fallback.call(0x27eac, {m.g(0xfcd43), m.g(0xfcd2e), 0x48c});
    const std::uint32_t r = fallback.call(0x12e60, {});
    fallback.call(0x1422c, {0, m.g(0xfcd67), r});  // "Could not create entity."
  }
  m.w32(e + 0xb0, e + 0x34);
  const std::uint32_t model = load_model(m, fallback, ebp - 0x30 - 8, obj);  // 0xba4a4
  if (model == 0) {
    fallback.call(0x27714, {e, m.g(0xfcd80), 0x494});
    shut_down_3d(m, fallback);  // 0xbccf8
    fallback.call(0x27eac, {m.g(0xfcdaf), m.g(0xfcd95)});
    fallback.call(0x27eac, {m.g(0xfcdc8), m.g(0xfcdb3), 0x496});
    const std::uint32_t r = fallback.call(0x12e60, {});
    fallback.call(0x1422c, {0, m.g(0xfcdec), r});  // "Can not load object file!"
  }
  const std::uint32_t rec = fallback.call(0x276ec, {0x68, m.g(0xfce1b), m.g(0xfce06), 0x49b});
  m.w32(rec, 0x3e800);
  m.w32(rec + 4, 0x300);
  m.w32(rec + 8, model);
  m.w32(rec + 0x34, 0);
  m.w32(rec + 0x38, 0);
  m.w32(rec + 0x3c, model);
  m.w32(m.r32(e + 0xb0) + 0x18, rec);
  m.w32(e + 0x2c, 0);
  m.w32(e + 0x30, 0);
  load_materials(m, fallback, ebp - 0x30 - 0xc, m.r32(m.r32(m.r32(e + 0xb0) + 0x18) + 8), mtl);  // 0xbaacc
  for (std::uint32_t o = 4; o <= 0x1c; o += 4) m.w32(e + o, 0);
  m.w32(e + 0x28, 0);
  return e;
}

void free_entity(Mem& m, Fallback& fallback, std::uint32_t e, bool keep_model) {
  if (e == 0) return;
  if (m.r32(e + 0x30) != 0) free_anim_texture(m, fallback, m.r32(e + 0x30));  // 0x8941b
  m.w32(e + 0x30, 0);
  if (!keep_model) fallback.call(0xba96c, {m.r32(m.r32(m.r32(e + 0xb0) + 0x18) + 8)});
  m.w32(m.g(0x2113c0), m.r32(m.g(0x2113c0)) - 1);
  fallback.call(0x27714, {m.r32(m.r32(e + 0xb0) + 0x18), m.g(0xfce23), 0x4d5});
  fallback.call(0x27714, {e, m.g(0xfce38), 0x4d6});
}

void remove_ship(Mem& m, Fallback& fallback, std::uint32_t ship) {
  if (ship == 0) return;
  auto list = [&] { return m.r32(m.g(0x211380)); };
  auto kind = [&](std::uint32_t s) { return std::int32_t(m.r32(s + 0x15)) >> 24; };
  std::uint32_t found = 0xffffffffu;
  for (std::uint32_t i = 0; i < m.r32(list()); ++i)
    if (m.r32(list() + 0x10 + 4 * i) == ship) {
      found = i;
      break;
    }
  clear_blip(m, m.r32(ship + 0x1c));  // 0x92ca0
  if (found == 0xffffffffu) return;
  if (m.r32(ship + 0xcc) != 0) fallback.call(0xa8ae4, {m.r32(ship + 0xcc)});
  m.w32(ship + 0xcc, 0);
  if (m.r32(list()) - 1 > found)
    for (std::uint32_t i = found; i < m.r32(list()) - 1; ++i) m.w32(list() + 0x10 + 4 * i, m.r32(list() + 0x14 + 4 * i));
  m.w32(list(), m.r32(list()) - 1);
  m.w32(list() + 0x10 + 4 * m.r32(list()), 0);
  const std::uint32_t count = m.g(0x21138c) + std::uint32_t(kind(ship)) * 4;
  m.w32(count, m.r32(count) - 1);
  const std::uint32_t remains = m.r32(m.g(0x21138c) + std::uint32_t(kind(ship)) * 4) != 0 ? 1 : 0;
  bool fighting = false;
  if (m.r32(list()) > 1)
    for (std::uint32_t i = 0; i < m.r32(list()); ++i) {
      const std::uint32_t s = m.r32(list() + 0x10 + 4 * i);
      if ((m.r8(s + 0x2b) & 8) == 0 && kind(s) != 2) {
        fighting = true;
        break;
      }
    }
  if (!fighting) {
    m.w32(list() + 4, 0);
    if (kind(ship) != 2 && m.r32(list() + 0xc) != 0 && m.r8(m.g(0x20fc54)) == 0) {
      const std::uint32_t p = m.r32(list() + 0xc) + 0x15c;
      m.w32(p + 0x10, 0);
      m.w32(m.r32(list() + 0xc) + 0x190, 0);
      m.w8(m.r32(list() + 0xc) + 0x1c4, 0);
      m.w8(m.r32(list() + 0xc) + 0x554, 0);
      m.w32(m.r32(list() + 0xc) + 0x548, 0);
      m.w32(p + 4, 0);
      m.w32(p + 8, 0);
      m.w32(p + 0xc, 0);
      m.w32(p + 0x14, 1);
      fallback.call(0x7a2cc, {0});
      sound_later(m, fallback, std::int32_t(0), std::int32_t(0x5af), std::uint8_t(0));
    }
  } else {
    const std::uint32_t player = m.r32(list() + 0xc);
    if ((m.r32(player + 0x548) == ship || m.r32(m.r32(list() + 0xc) + 0x548) == 0) && m.r32(m.r32(list() + 0xc) + 0x24) == 0 &&
        kind(ship) != 2)
      acquire_target(m, fallback, m.r32(list() + 0xc));  // 0x78440
  }
  if (kind(ship) != 2) {
    cut_engineering(m, fallback, m.r32(ship + 0x564));   // 0x70430
    free_engineering(m, fallback, m.r32(ship + 0x564));  // 0x70a3c
  } else {
    cut_engineering(m, fallback, m.r32(ship + 0x564));
  }
  m.w32(ship + 0x564, 0);
  drop_camera_requests(m, ship);  // 0x8f619
  wipe_sensor_marker(m, ship);    // 0x8a9c5
  if (m.r32(m.r32(ship + 0x704) + 0x30) != 0) free_anim_texture(m, fallback, m.r32(m.r32(ship + 0x704) + 0x30));  // 0x8941b
  m.w32(m.r32(ship + 0x704) + 0x30, 0);
  if (m.r32(ship + 0x11c) != 0) free_texture_swaps(m, fallback, m.r32(ship + 0x11c), remains != 0);  // 0x7af06
  m.w32(ship + 0x11c, 0);
  free_shield_anim(m, fallback, ship);  // 0x93a87
  if (m.r32(ship + 0x704) != 0) free_entity(m, fallback, m.r32(ship + 0x704), remains != 0);  // 0x95500
  m.w32(ship + 0x704, 0);
  if (m.r32(ship + 0x70c) != 0) free_entity(m, fallback, m.r32(ship + 0x70c), remains != 0);
  m.w32(ship + 0x70c, 0);
  if (m.r32(ship + 0x120) != 0) fallback.call(0x221b8, {m.r32(ship + 0x120)});  // SoundUnload
  if (m.r32(ship + 0x124) != 0) fallback.call(0x221b8, {m.r32(ship + 0x124)});
  if (m.r8(ship + 0x29) & 4) free_torpedo_launcher(m, fallback, ship, remains);  // 0x85d5c
  if (m.r8(ship + 0x29) & 2) free_phasers(m, fallback, ship, remains);           // 0x8879a
  detach_tactics(m, fallback, ship);                                                // 0x7d070
  if (m.r32(ship + 0xc4) == 0 || remains != 0)
    fallback.call(0x27eac, {m.g(0xfcc9d)});  // "Instance skipped.\n"
  else
    fallback.call(0xba96c, {m.r32(m.r32(m.r32(ship + 0xc4) + 0x18) + 8)});
  fallback.call(0x27714, {m.r32(m.r32(ship + 0xc4) + 0x18), m.g(0xfccb0), 0x34b});
  if (m.r32(list()) <= 1) {
    m.w32(list() + 4, 0);
    m.w8(m.g(0x210d54), 0);
    alert_off(m, fallback);  // 0x7865d
    m.w8(m.g(0x210d54), 1);
  } else if (m.r32(list()) == 2 && kind(m.r32(list() + 0x14)) == 8) {
    m.w8(m.g(0x210d54), 0);
    alert_off(m, fallback);
    m.w8(m.g(0x210d54), 1);
  }
  if (kind(ship) == 10 && m.r8(m.g(0x211400)) != 0) m.w8(m.g(0x211400), 0);
  fallback.call(0x27714, {ship, m.g(0xfccc5), 0x365});
}

namespace {
// The library's out-of-memory report for a cache entry (0xbb140 / 0xbb384).
void cache_report(Mem& m, Fallback& fallback, std::uint32_t a, std::uint32_t b) {
  fallback.call(0x9a767, {});
  fallback.call(0x9a744, {m.g(a)});
  fallback.call(0x9a744, {m.g(b)});
  fallback.call(0x9a660, {});
  fallback.call(0x9a744, {m.g(0x101d84)});
  fallback.call(0x9a778, {});
  fallback.call(0x9a6a0, {});
}

bool same_ext(Mem& m, std::uint32_t a, std::uint32_t b, std::uint32_t n) {  // 0xb1809 strnicmp == 0
  for (; n != 0; --n, ++a, ++b) {
    std::uint8_t x = m.r8(a), y = m.r8(b);
    if (x >= 'A' && x <= 'Z') x = std::uint8_t(x + 0x20);
    if (y >= 'A' && y <= 'Z') y = std::uint8_t(y + 0x20);
    if (x != y) return false;
    if (y == 0) return true;
  }
  return true;
}
}  // namespace

void load_materials(Mem& m, Fallback& fallback, std::uint32_t esp, std::uint32_t model, std::uint32_t name) {
  for (std::uint32_t e = m.r32(m.g(0x23699c)); e != 0; e = m.r32(e + 0x5c))
    if (str_same(m, e, name)) {
      m.w32(e + 0x50, m.r32(e + 0x50) + 1);
      m.w32(model + 0xc, m.r32(e + 0x58));
      return;
    }
  const std::uint32_t b = esp - 0x10 - 0xb0, text = b, path = b + 0x50, word = b + 0xa0, size = b + 0xa4, scale = b + 0xa8,
                      count = b + 0xac;
  auto tail = [&](std::uint32_t last) {
    fallback.call(0x9a744, {m.g(last)});
    fallback.call(0x9a660, {});
    fallback.call(0x9a744, {m.g(0x101d84)});
    fallback.call(0x9a778, {});
    fallback.call(0x9a6a0, {});
  };
  str_copy(m, path, m.g(0x16cb24));  // "OBJECT\"
  str_append(m, path, name);
  m.w32(word, fallback.call(0x9a7ed, {path, m.g(0x101d38)}));
  if (m.r32(word) == 0) {
    str_copy(m, path, name);
    m.w32(word, fallback.call(0x9a7ed, {path, m.g(0x101d38)}));
  }
  if (m.r32(word) == 0) {
    fallback.call(0x9a767, {});
    fallback.call(0x9a5b8, {text, m.g(0x101d4c), path});
    fallback.call(0x9a744, {text});
    tail(0x102030);
  }
  fallback.call(0x9a9ce, {size, 4});
  const std::uint32_t data = fallback.call(0x9a789, {m.r32(size)});
  if (data == 0) {
    fallback.call(0x9a8fb, {});
    fallback.call(0x9a767, {});
    fallback.call(0x9a5b8, {text, m.g(0x102050), path});
    fallback.call(0x9a744, {text});
    tail(0x102070);
  }
  fallback.call(0x9a9ce, {count, 4});
  m.w32(word, 0);
  fallback.call(0x9a9ce, {word, 2});
  if (m.r32(word) != 0x6e) {
    fallback.call(0x9a8fb, {});
    m.wf(scale, float(double(std::int32_t(m.r32(word))) * m.rd(m.g(0x1020fb))));
    fallback.call(0x9a767, {});
    fallback.call(0x9a5dd, {text, m.g(0x102090), m.r32(scale)});
    fallback.call(0x9a744, {text});
    fallback.call(0x9a5dd, {text, m.g(0x1020b8), 0x3f8ccccd});
    fallback.call(0x9a744, {text});
    tail(0x1020dc);
  }
  fallback.call(0x9aae3, {0x1e, 0});
  fallback.call(0x9a9ce, {data, m.r32(size)});
  fallback.call(0x9a8fb, {});
  // 0xbb140: the cache entry.
  const std::uint32_t e = fallback.call(0x9a789, {0x60});
  if (e != 0) {
    str_copy(m, e, name);
    m.w32(e + 0x50, 0);
    m.w32(e + 0x54, m.r32(count));
    m.w32(e + 0x58, data);
    m.w32(e + 0x5c, m.r32(m.g(0x23699c)));
    m.w32(m.g(0x23699c), e);
  } else {
    cache_report(m, fallback, 0x1021d8, 0x102210);
  }
  m.w32(model + 0xc, data);
  m.w32(word, 0);
  std::uint32_t mat = data;
  for (std::int32_t i = 0; i < std::int32_t(m.r32(count)); ++i, mat += 0x24) {
    m.w32(mat + 0xc, 0);
    if (m.r8(mat + 0x10) != 0) fallback.call(0xb9dc8, {mat + 0x10, mat, model});
    m.w32(word, std::uint32_t(i + 1));
  }
}

void load_texture(Mem& m, Fallback& fallback, std::uint32_t esp, std::uint32_t name, std::uint32_t mat, std::uint32_t model) {
  const std::uint32_t b = esp - 0xc - 0x70, path = b, info = b + 0x50, ext = b + 0x64;
  str_copy(m, path, m.g(0x16cad4));  // "TEXTURE\"
  str_append(m, path, name);
  std::uint32_t f = fallback.call(0x9a7ed, {path, m.g(0x101d38)});
  if (f == 0) {
    str_copy(m, path, name);
    f = fallback.call(0x9a7ed, {path, m.g(0x101d38)});
  }
  if (f == 0) return;
  // 0xbb400: already decoded?
  for (std::uint32_t e = m.r32(m.g(0x236998)); e != 0; e = m.r32(e + 0x58))
    if (str_same(m, e, path)) {
      m.w32(e + 0x50, m.r32(e + 0x50) + 1);
      m.w32(mat + 0xc, m.r32(e + 0x54));
      fallback.call(0x9a8fb, {});
      return;
    }
  // 0xbeb60: the extension
  {
    std::uint32_t p = path;
    if (m.r8(p) != 0)
      while (m.r8(p) != '.') {
        const std::uint8_t next = m.r8(p + 1);
        ++p;
        if (next == 0) break;
      }
    if (m.r8(p) == '.') ++p;
    std::uint32_t o = ext;
    std::uint8_t c;
    while ((c = m.r8(p)) != 0) {
      m.w8(o++, c);
      ++p;
    }
    m.w8(o, 0);
  }
  std::int32_t r = -1;
  m.w32(b + 0x5c, 0);
  m.w32(b + 0x60, 0);
  if (same_ext(m, ext, m.g(0x101d3c), 3))
    r = std::int16_t(decode_gif(m, fallback, info, esp - 0x84));  // 0xbeb94 IMG
  else if (same_ext(m, ext, m.g(0x101d40), 3))
    r = std::int16_t(decode_lbm(m, fallback, info, esp - 0x84));  // 0xbf428 LBM
  else if (same_ext(m, ext, m.g(0x101d44), 3))
    r = std::int16_t(decode_pcx(m, fallback, info));  // 0xbfa1c PCX
  fallback.call(0x9a8fb, {});
  if (r != 0) return;
  const std::uint32_t t = fallback.call(0x9a789, {0x1c});
  if (t == 0) {
    fallback.call(0x9a7bf, {m.r32(b + 0x60)});
    fallback.call(0x9a7bf, {m.r32(b + 0x5c)});
    return;
  }
  if (m.r32(model) != 0)
    fallback.call(0x9a7bf, {m.r32(b + 0x5c)});
  else
    m.w32(model, m.r32(b + 0x5c));
  m.w32(t, 0);
  m.w32(t + 0xc, std::uint32_t(std::int32_t(std::int16_t(m.r16(b + 0x50)))));
  m.w32(t + 0x10, std::uint32_t(std::int32_t(std::int16_t(m.r16(b + 0x52)))));
  m.w32(t + 0x14, m.r32(b + 0x60));
  m.w32(t + 0x18, 0);
  m.w32(mat + 0xc, t);
  // 0xbb384: the cache entry.
  const std::uint32_t e = fallback.call(0x9a789, {0x5c});
  if (e != 0) {
    str_copy(m, e, path);
    m.w32(e + 0x50, 0);
    m.w32(e + 0x54, t);
    m.w32(e + 0x58, m.r32(m.g(0x236998)));
    m.w32(m.g(0x236998), e);
  } else {
    cache_report(m, fallback, 0x102230, 0x102264);
  }
}

void release_texture(Mem& m, Fallback& fallback, std::uint32_t t) {
  std::uint32_t prev = 0;
  for (std::uint32_t e = m.r32(m.g(0x236998)); e != 0; prev = e, e = m.r32(e + 0x58)) {
    if (m.r32(e + 0x54) != t) continue;
    if (m.r32(e + 0x50) != 0) {
      m.w32(e + 0x50, m.r32(e + 0x50) - 1);
      return;
    }
    if (t != 0) {
      fallback.call(0x9a7bf, {m.r32(t + 0x14)});
      fallback.call(0x9a7bf, {m.r32(t + 0x18)});
      fallback.call(0x9a7bf, {t});
    }
    if (prev != 0)
      m.w32(prev + 0x58, m.r32(e + 0x58));
    else
      m.w32(m.g(0x236998), m.r32(e + 0x58));
    fallback.call(0x9a7bf, {e});
    return;
  }
}

void release_materials(Mem& m, Fallback& fallback, std::uint32_t mats) {
  std::uint32_t prev = 0;
  for (std::uint32_t e = m.r32(m.g(0x23699c)); e != 0; prev = e, e = m.r32(e + 0x5c)) {
    if (m.r32(e + 0x58) != mats) continue;
    if (m.r32(e + 0x50) != 0) {
      m.w32(e + 0x50, m.r32(e + 0x50) - 1);
      return;
    }
    const std::uint32_t data = m.r32(e + 0x58);
    std::int32_t n = std::int32_t(m.r32(e + 0x54));
    if (data != 0) {
      std::uint32_t mat = mats;
      while (--n != -1) {
        if (m.r32(mat + 0xc) != 0) release_texture(m, fallback, m.r32(mat + 0xc));  // 0xbb2fc
        mat += 0x24;
      }
      fallback.call(0x9a7bf, {data});
    }
    if (prev != 0)
      m.w32(prev + 0x5c, m.r32(e + 0x5c));
    else
      m.w32(m.g(0x23699c), m.r32(e + 0x5c));
    fallback.call(0x9a7bf, {e});
    return;
  }
}

void release_model(Mem& m, Fallback& fallback, std::uint32_t model) {
  std::uint32_t prev = 0;
  for (std::uint32_t e = m.r32(m.g(0x2369a8)); e != 0; prev = e, e = m.r32(e + 0x58)) {
    if (m.r32(e + 0x54) != model) continue;
    if (m.r32(e + 0x50) != 0) {
      m.w32(e + 0x50, m.r32(e + 0x50) - 1);
      return;
    }
    if (model != 0) {
      fallback.call(0x9a7bf, {m.r32(model)});
      release_materials(m, fallback, m.r32(model + 0xc));  // 0xbb0a0
      fallback.call(0x9a7bf, {model});
    }
    if (prev != 0)
      m.w32(prev + 0x58, m.r32(e + 0x58));
    else
      m.w32(m.g(0x2369a8), m.r32(e + 0x58));
    fallback.call(0x9a7bf, {e});
    return;
  }
}

void shut_down_3d(Mem& m, Fallback& fallback) {
  auto freep = [&](std::uint32_t p) { fallback.call(0x9a7bf, {p}); };
  auto head = [&](std::uint32_t a) { return m.r32(m.g(a)); };
  freep(head(0x16cb80));
  freep(head(0x16cb7c));
  // 0xba098
  while (head(0x2369a0) != 0) {
    freep(m.r32(head(0x2369a0)));
    const std::uint32_t e = head(0x2369a0);
    m.w32(m.g(0x2369a0), m.r32(e + 4));
    freep(e);
  }
  while (head(0x2369a8) != 0) {
    const std::uint32_t r = m.r32(head(0x2369a8) + 0x54);
    if (r != 0) {
      freep(m.r32(r));
      release_materials(m, fallback, m.r32(r + 0xc));  // 0xbb0a0
      freep(r);
    }
    const std::uint32_t e = head(0x2369a8);
    m.w32(m.g(0x2369a8), m.r32(e + 0x58));
    freep(e);
  }
  while (head(0x23699c) != 0) {
    const std::uint32_t e0 = head(0x23699c);
    std::uint32_t mat = m.r32(e0 + 0x58);
    const std::uint32_t data = mat;
    std::uint32_t n = m.r32(e0 + 0x54);
    if (mat != 0) {
      while (--n != 0xffffffffu) {
        if (m.r32(mat + 0xc) != 0) release_texture(m, fallback, m.r32(mat + 0xc));  // 0xbb2fc
        mat += 0x24;
      }
      freep(data);
    }
    const std::uint32_t e = head(0x23699c);
    m.w32(m.g(0x23699c), m.r32(e + 0x5c));
    freep(e);
  }
  while (head(0x236998) != 0) {
    const std::uint32_t t = m.r32(head(0x236998) + 0x54);
    if (t != 0) {
      freep(m.r32(t + 0x14));
      freep(m.r32(t + 0x18));
      freep(t);
    }
    const std::uint32_t e = head(0x236998);
    m.w32(m.g(0x236998), m.r32(e + 0x58));
    freep(e);
  }
  while (head(0x2369f4) != 0) {
    const std::uint32_t e = head(0x2369f4);
    m.w32(m.g(0x2369f4), m.r32(e + 0x54));
    freep(e);
  }
  m.w32(m.g(0x16cb80), 0);
  m.w32(m.g(0x16cb7c), 0);
  m.w32(m.g(0x16cb78), 0);
}

}  // namespace afu::space
