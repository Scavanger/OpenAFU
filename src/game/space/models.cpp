// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/models.h"

#include "afu/space/fx.h"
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
  const std::uint32_t model = fallback.call(0xba4a4, {obj});
  if (model == 0) {
    fallback.call(0x27714, {e, m.g(0xfcd80), 0x494});
    fallback.call(0xbccf8, {});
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
  fallback.call(0xbaacc, {m.r32(m.r32(m.r32(e + 0xb0) + 0x18) + 8), mtl});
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
      fallback.call(0xbb0a0, {m.r32(model + 0xc)});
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

}  // namespace afu::space
