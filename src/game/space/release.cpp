// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/release.h"

#include "afu/space/camera.h"
#include "afu/space/fx.h"
#include "afu/space/lists.h"
#include "afu/space/stars.h"

namespace afu::space {

namespace {
void free_mem(Mem& m, Fallback& fallback, std::uint32_t p, std::uint32_t file, std::uint32_t line) {
  fallback.call(0x27714, {p, m.g(file), line});  // Free
}
}  // namespace

void clear_blip(Mem& m, std::uint32_t bit) {
  m.w32(m.g(0x21137c), m.r32(m.g(0x21137c)) & ~(1u << (bit & 0x1f)));
}

void cut_engineering(Mem& m, Fallback& fallback, std::uint32_t eng) {
  const std::uint32_t systems = m.r32(eng + 0x20);
  if (m.r32(eng + 0x4c) == 0 || eng == m.r32(m.g(0x1896a8))) {
    for (std::uint32_t i = 0; i < m.r32(eng + 0x24); ++i) {
      const std::uint32_t s = systems + i * 0x9c;
      const std::uint32_t a = m.r32(s + 0x88), b = m.r32(s + 0x8c);
      if (a != 0) m.w32(a + 0x2c, 0);
      if (b != 0) m.w32(b + 0x2c, 0);
      m.w32(s + 0x88, 0);
      m.w32(s + 0x8c, 0);
    }
    m.w32(eng + 0x4c, 0);
    reset_power(m, eng);
  }
  free_engineering_lists(m, fallback, eng);
}

void reset_power(Mem& m, std::uint32_t eng) {
  if (eng == 0) eng = m.r32(m.g(0x1896a8));
  if (eng == 0) return;
  for (std::int32_t i = 0; i < std::int32_t(m.r32(eng + 0x24)); ++i) {
    const std::uint32_t s = m.r32(eng + 0x20) + std::uint32_t(i) * 0x9c;
    m.w32(s + 0x58, 0);
    m.w32(s + 0x5c, 0);
  }
  for (std::uint32_t i = 0; i < 0x46; ++i) m.w32(m.g(0x161388) + i * 0x30, 0);
  for (std::uint32_t o : {0x54u, 0x64u, 0x68u, 0x80u, 0x84u, 0x98u}) m.w32(eng + o, 0);
}

void free_engineering_lists(Mem& m, Fallback& fallback, std::uint32_t eng) {
  static const std::uint32_t kOwn[8] = {0x28, 0x40, 0x2c, 0x44, 0x30, 0x38, 0x3c, 0x34};
  static const std::uint32_t kShared[6] = {0x28, 0x3c, 0x38, 0x2c, 0x34, 0x30};
  const bool own = m.r32(eng + 0x4c) == 0 || eng == m.r32(m.g(0x1896a8));
  auto one = [&](std::uint32_t o) {
    if (m.r32(eng + o) != 0) list_free_all(m, fallback, m.r32(eng + o), 0);  // 0x2b5fd
    m.w32(eng + o, 0);
  };
  if (own)
    for (std::uint32_t o : kOwn) one(o);
  else
    for (std::uint32_t o : kShared) one(o);
}

void free_engineering(Mem& m, Fallback& fallback, std::uint32_t eng) {
  if (eng == 0) return;
  if (m.r32(eng + 0x20) != 0) free_mem(m, fallback, m.r32(eng + 0x20), 0xf8494, 0x188);
  m.w32(eng + 0x20, 0);
  free_mem(m, fallback, eng, 0xf84a7, 0x18c);
}

void drop_camera_requests(Mem& m, std::uint32_t object) {
  if (m.r32(m.g(0x211340)) == 0) return;
  for (std::uint32_t i = 0; i < 0x32; ++i) {
    const std::uint32_t r = m.r32(m.g(0x211340)) + i * 0x18;
    if (m.r32(r + 4) == object) {
      m.w32(r + 0x10, 0);
      m.w32(r + 4, 0);
      m.w32(r, 0);
      m.w32(r + 0xc, 0);
    }
  }
  pick_camera_request(m);  // 0x8f692
}

void wipe_sensor_marker(Mem& m, std::uint32_t s) {
  if (m.r8(s + 0x7a4) == 0) return;
  const std::uint32_t r = m.r32(m.g(0x167b04));
  if (m.r8(s + 0x711) != 0 && (m.r8(m.r32(m.g(0x1896a4)) + 0x74)) == 1 && m.r32(m.g(0x167744)) == 7) {
    vline(m, m.r32(s + 0x71c), m.r32(s + 0x720) + r, m.r32(s + 0x728), 0x82);
    clear_rows(m, std::int32_t(m.r32(s + 0x71c) - r), std::int32_t(m.r32(s + 0x720) - r), std::int32_t(m.r32(s + 0x71c) + r),
               std::int32_t(m.r32(s + 0x720) + r), 0x82);
  }
  m.w8(s + 0x711, 0);
  mark_dirty_rows(m, 4, 0x17, 0x111, 0x10b);
}

void free_texture(Mem& m, Fallback& fallback, std::uint32_t t) {
  if (m.r32(t + 0x14) != 0) free_mem(m, fallback, m.r32(t + 0x14), 0xfbffa, 0xae);
  m.w32(t + 0x14, 0);
  free_mem(m, fallback, t, 0xfc00f, 0xb2);
}

void free_texture_swaps(Mem& m, Fallback& fallback, std::uint32_t t, bool instanced) {
  if (t == 0) return;
  if (instanced) fallback.call(0x27eac, {m.g(0xf9836)});  // "Skipping instanced textures\n"
  for (std::int32_t i = 0; i < std::int32_t(m.r32(t)); ++i) {
    const std::uint32_t k = std::uint32_t(i) * 4;
    if (m.r32(m.r32(t + 8) + k) != 0 && m.r32(m.r32(t + 0xc) + k) != 0) m.w32(m.r32(m.r32(t + 0xc) + k), m.r32(m.r32(t + 8) + k));
    if (m.r32(m.r32(t + 4) + k) != 0) free_texture(m, fallback, m.r32(m.r32(t + 4) + k));  // 0x88f50
  }
  free_mem(m, fallback, m.r32(t + 4), 0xf9853, 0x1c9);
  free_mem(m, fallback, m.r32(t + 8), 0xf9863, 0x1ca);
  free_mem(m, fallback, m.r32(t + 0xc), 0xf9873, 0x1cb);
  free_mem(m, fallback, t, 0xf9883, 0x1cc);
}

std::uint32_t free_anim(Mem& m, Fallback& fallback, std::uint32_t a) {
  if (a == 0 || m.r32(a) != 0x53505254) {
    fallback.call(0x27eac, {m.g(0xf921b), m.g(0xf91f6)});
    fallback.call(0x27eac, {m.g(0xf9231), m.g(0xf921f), 0xbf});
    const std::uint32_t r = fallback.call(0x12e60, {});
    fallback.call(0x1422c, {0, m.g(0xf9255), r});  // "Tried to delete a nonexistent Anim!"
    return 0;
  }
  m.w32(a, 0);
  if (m.r32(a + 0x7c) == 0) {
    fallback.call(0x27eac, {m.g(0xf929b), m.g(0xf927a)});
    fallback.call(0x27eac, {m.g(0xf92b1), m.g(0xf929f), 0xc7});
    const std::uint32_t r = fallback.call(0x12e60, {});
    fallback.call(0x1422c, {0, m.g(0xf92d5), r});  // "Anim file buffer seems corrupt!"
    return 0;
  }
  fallback.call(0x21655, {m.r32(a + 0x7c)});  // FreeChecked
  m.w32(a + 0x7c, 0);
  free_mem(m, fallback, a, 0xf92f6, 0xcf);
  return 1;
}

void free_shield_anim(Mem& m, Fallback& fallback, std::uint32_t s) {
  if (m.r32(m.r32(s + 0x70c) + 0x2c) != 0) free_anim(m, fallback, m.r32(m.r32(s + 0x70c) + 0x2c));
}

void stop_torpedoes_of(Mem& m, std::uint32_t s) {
  for (std::int32_t i = 0; i < 100; ++i) {
    const std::uint32_t t = m.r32(m.g(0x210e98)) + std::uint32_t(i) * 0x58;
    if (m.r32(t + 0x4c) == s) m.w8(t + 1, 0);
  }
  m.w32(m.g(0x210e90), 0);
  for (std::int32_t i = 0; i < 100; ++i)
    if (m.r8(m.r32(m.g(0x210e98)) + std::uint32_t(i) * 0x58 + 1) != 0) m.w32(m.g(0x210e90), m.r32(m.g(0x210e90)) + 1);
}

void free_torpedo_launcher(Mem& m, Fallback& fallback, std::uint32_t s, std::uint32_t keep) {
  stop_torpedoes_of(m, s);
  free_anim(m, fallback, m.r32(s + 0x55c));
  free_anim_texture(m, fallback, m.r32(s + 0x560));  // 0x8941b
  if (keep == 0) fallback.call(0xba96c, {m.r32(m.r32(m.r32(s + 0x558) + 0x18) + 8)});
  free_mem(m, fallback, m.r32(m.r32(s + 0x558) + 0x18), 0xfbc49, 0x1be);
  free_mem(m, fallback, m.r32(s + 0x558), 0xfbc5e, 0x1bf);
  m.w32(s + 0x558, 0);
  m.w32(s + 0x55c, 0);
  m.w32(s + 0x560, 0);
}

void free_phasers(Mem& m, Fallback& fallback, std::uint32_t s, std::uint32_t keep) {
  fallback.call(0x279a4, {});  // an empty routine, called as the original does (other natives declare it)
  if (m.r32(s + 0x598) != 0) free_anim(m, fallback, m.r32(s + 0x598));
  m.w32(s + 0x598, 0);
  fallback.call(0x279a4, {});
  for (std::uint32_t i = 0; i < m.r32(s + 0x590); ++i) {
    const std::uint32_t e = s + i * 0x3c;
    if (m.r32(e + 0x5a4) != 0) {
      free_anim_texture(m, fallback, m.r32(e + 0x5a4));
      m.w32(e + 0x5a4, 0);
    }
    m.w32(e + 0x5a0, 0);
    if (keep == 0) fallback.call(0xba96c, {m.r32(m.r32(m.r32(e + 0x59c) + 0x18) + 8)});
    free_mem(m, fallback, m.r32(m.r32(e + 0x59c) + 0x18), 0xfbefc, 0x7fb);
    free_mem(m, fallback, m.r32(e + 0x59c), 0xfbf11, 0x7fc);
  }
}

void free_tactics(Mem& m, Fallback& fallback, std::uint32_t t) {
  if (m.r32(t + 0x6c) != 0) list_free_all(m, fallback, m.r32(t + 0x6c), 0);
  m.w32(t + 0x6c, 0);
  for (std::uint32_t i = 0; i <= m.r32(t + 0x54); ++i) {
    list_free_all(m, fallback, m.r32(t + 0x2c + i * 4), 0);
    m.w32(t + 0x2c + i * 4, 0);
  }
  if (m.r8(t + 0x18) == 0) free_mem(m, fallback, m.r32(t + 4), 0xf9c24, 0x1e6);
  m.w32(t + 0x10, 0);
  free_mem(m, fallback, t, 0xf9c39, 0x1ea);
}

void detach_tactics(Mem& m, Fallback& fallback, std::uint32_t s) {
  if (s == 0) {
    fallback.call(0x27eac, {m.g(0xf9c95)});  // "Cannot dettach a tactic from a NULL entity.\n"
    return;
  }
  if (m.r32(s + 0x550) != 0) free_tactics(m, fallback, m.r32(s + 0x550));
  m.w32(s + 0x550, 0);
}

}  // namespace afu::space
