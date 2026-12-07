// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/sound.h"
#include "afu/space/levels.h"

#include "afu/space/lists.h"
#include "afu/space/small.h"

namespace afu::space {

namespace {

struct Channel {
  Mem& m;
  std::uint32_t i;
  std::uint32_t at(std::uint32_t o) { return m.g(0x164be4 + o) + i * 0x14; }
  std::uint32_t sound() { return m.r32(at(0)); }
  std::int32_t how() { return std::int32_t(m.r32(at(4))); }
  std::uint32_t queue() { return m.r32(at(0x10)); }
};

std::int32_t clk(Mem& m) { return std::int32_t(m.r32(m.g(0x159554))); }
bool sound_on(Mem& m) { return m.r8(m.g(0x189558)) != 0; }
std::uint32_t free_fn(Mem& m) { return m.g(0x27714); }  // Free, as ListFreeAll's callback

void unload_if_loaded(Mem& m, Fallback& fb, Channel& c) {
  if (c.how() == 2 || c.how() == 5) fb.call(0x221b8, {c.sound()});  // SoundUnload
}

void free_queue(Mem& m, Fallback& fb, Channel& c) {
  if (c.queue() != 0) list_free_all(m, fb, c.queue(), free_fn(m));  // 0x2b5fd
  m.w32(c.at(0x10), 0);
}

}  // namespace

std::int32_t free_channel(Mem& m, Fallback& fb, std::uint8_t steal) {
  for (std::uint32_t i = 0; i < 3; ++i) {
    Channel c{m, i};
    if (c.sound() != 0) {
      if (std::uint8_t(fb.call(0x225b8, {c.sound()})) != 0) continue;  // still playing
      if (c.queue() != 0) continue;
      unload_if_loaded(m, fb, c);
      m.w32(c.at(0), 0);
      m.w32(c.at(0xc), 0xffffffffu);
      m.w32(c.at(4), 0xffffffffu);
      return std::int32_t(i);
    }
    m.w32(c.at(0xc), 0xffffffffu);
    m.w32(c.at(4), 0xffffffffu);
    free_queue(m, fb, c);
    return std::int32_t(i);
  }
  if (steal == 0) return -1;
  std::uint32_t best_age = 0xffffffffu;
  std::int32_t best = -1;
  for (std::uint32_t i = 0; i < 3; ++i) {
    Channel c{m, i};
    if (c.sound() == 0 || c.queue() != 0) continue;
    const std::uint32_t age = std::uint32_t(clk(m)) - m.r32(c.at(8));
    if (age < best_age) {
      best_age = age;
      best = std::int32_t(i);
    }
  }
  if (best == -1) best = 0;
  Channel c{m, std::uint32_t(best)};
  if (c.how() == 2 || c.how() == 5) {
    fb.call(0x221b8, {c.sound()});
    m.w32(c.at(0), 0);
  }
  if (c.how() == 1 || c.how() == 4) {
    fb.call(0x22474, {c.sound()});
    m.w32(c.at(0), 0);
  }
  if (c.queue() != 0) {
    list_free_all(m, fb, c.queue(), free_fn(m));
    m.w32(c.at(0x10), 0);
  }
  if ((c.how() == 2 || c.how() == 5) && c.sound() != 0) fb.call(0x221b8, {c.sound()});
  m.w32(c.at(0xc), 0xffffffffu);
  m.w32(c.at(4), 0xffffffffu);
  m.w32(c.at(0), 0);
  return best;
}

std::uint32_t play_sound(Mem& m, Fallback& fb, std::uint32_t sound, std::int32_t how, std::uint32_t index, std::uint8_t steal,
                         std::uint32_t volume) {
  if (how == 0 && m.r8(m.g(0x189559)) == 0) return 0;
  if (!sound_on(m)) return 0;
  const std::uint32_t current = m.g(0x164be0);
  auto start = [&](std::int32_t ch, std::uint32_t handle, std::uint32_t kind) {
    Channel c{m, std::uint32_t(ch)};
    m.w32(c.at(0), handle);
    m.w32(c.at(4), kind);
    m.w32(c.at(8), std::uint32_t(clk(m)));
    m.w32(c.at(0xc), index);
    m.w32(current, std::uint32_t(ch));
  };
  switch (how) {
    case 0:
      if (sound == 0 || m.r8(sound) == 0) return 0;
      fb.call(0x22828, {sound, 1, 0, m.r32(m.g(0x102ac0))});
      m.w32(current, 0xffffffffu);
      return 0;
    case 1: {
      if (sound == 0) return 0;
      const std::int32_t ch = free_channel(m, fb, steal);  // 0x75719
      if (ch == -1) {
        m.w32(current, 0xffffffffu);
        return 0;
      }
      fb.call(0x226b0, {0, m.r32(m.g(0x164c20) + index * 4)});  // SoundSetVolume
      fb.call(0x22350, {sound, volume});                        // SoundPlay
      start(ch, sound, 1);
      return sound;
    }
    case 2:
    case 4:
    case 5: {
      if (sound == 0) return 0;
      const std::int32_t ch = free_channel(m, fb, steal);
      if (ch == -1) {
        m.w32(current, 0xffffffffu);
        return 0;
      }
      fb.call(0x226b0, {0, m.r32(m.g(0x164c20) + index * 4)});
      const std::uint32_t h = fb.call(0x22708, {0, sound, how == 5 ? 1u : 0u, 0, volume});
      start(ch, h, std::uint32_t(how));
      return m.r32(Channel{m, std::uint32_t(ch)}.at(0));
    }
    case 3:
      for (std::uint32_t i = 0; i < 3; ++i) {
        Channel c{m, i};
        if (c.sound() != 0) {
          fb.call(0x22474, {c.sound()});
          unload_if_loaded(m, fb, c);
          m.w32(c.at(0), 0);
        }
        m.w32(c.at(0xc), 0xffffffffu);
        m.w32(c.at(4), 0xffffffffu);
        free_queue(m, fb, c);
      }
      list_free_all(m, fb, m.r32(m.g(0x210d4c)), free_fn(m));
      m.w32(m.g(0x210d4c), 0);
      m.w32(current, 0xffffffffu);
      return 0;
    case 6:
      if (sound == 0) return 0;
      for (std::uint32_t i = 0; i < 3; ++i) {
        Channel c{m, i};
        if (c.sound() != sound) continue;
        fb.call(0x22474, {c.sound()});
        unload_if_loaded(m, fb, c);
        m.w32(c.at(0xc), 0xffffffffu);
        m.w32(c.at(4), 0xffffffffu);
        free_queue(m, fb, c);
        m.w32(c.at(0), 0);
        return 0;
      }
      return 0;
    default: return 0;
  }
}

std::uint8_t sound_busy(Mem& m, Fallback& fb, std::uint32_t cat) {
  if (cat == 8) return 0;
  const std::uint32_t list = m.r32(m.g(0x211380));
  if (list == 0 || m.r32(list + 0xc) == 0) return 0;
  const std::uint32_t player = m.r32(m.r32(m.g(0x211380)) + 0xc);
  if ((m.r8(player + 0x28) & 0x80) != 0 || m.r32(m.r32(m.r32(m.g(0x211380)) + 0xc) + 0x24) != 0) return 1;
  if (cat == 7 && shields_percent(m, 0) == 0) return 1;
  for (std::uint32_t i = 0; i < 3; ++i) {
    Channel c{m, i};
    if (c.sound() == 0) continue;
    if (std::uint8_t(fb.call(0x225b8, {c.sound()})) == 0) continue;
    if (m.r32(c.at(0xc)) == cat) return 1;
  }
  return 0;
}

void sound_by_id(Mem& m, Fallback& fb, std::int32_t id, std::uint8_t steal) {
  if (!sound_on(m) || id < 0 || id > 0x83) return;
  const std::uint32_t e = m.g(0x164c4c) + std::uint32_t(id) * 0x14;
  if (std::int32_t(m.r32(e + 0xc)) > clk(m)) return;
  if (sound_busy(m, fb, m.r32(e)) != 0) return;  // 0x759d9
  if (m.r32(e + 8) != 0) {
    const std::uint32_t v = effects_volume(m);  // 0x13b74
    play_sound(m, fb, m.r32(e + 8), 1, m.r32(e), steal, v);
  } else {
    const std::uint32_t v = effects_volume(m);
    play_sound(m, fb, m.r32(e + 4), 2, m.r32(e), steal, v);
  }
  m.w32(e + 0xc, std::uint32_t(clk(m) + 0x5af) + m.r32(e + 0x10));
}

void sound_later(Mem& m, Fallback& fb, std::int32_t id, std::int32_t delay, std::uint8_t steal) {
  if (!sound_on(m) || id < 0 || id > 0x83) return;
  const std::uint32_t r = fb.call(0x276ec, {0xc, m.g(0xf8736), m.g(0xf8720), 0x2b8});  // AllocZeroed
  m.w32(r + 4, std::uint32_t(id));
  m.w32(r, std::uint32_t(delay + clk(m)));
  m.w8(r + 8, steal);
  m.w32(m.g(0x210d4c), list_push_back(m, fb, m.r32(m.g(0x210d4c)), r));  // 0x2b4fa
}

void stop_category(Mem& m, Fallback& fb, std::uint32_t cat) {
  if (!sound_on(m)) return;
  for (std::uint32_t i = 0; i < 3; ++i) {
    Channel c{m, i};
    if (c.sound() == 0 || m.r32(c.at(0xc)) != cat) continue;
    unload_if_loaded(m, fb, c);
    m.w32(c.at(0), 0);
    free_queue(m, fb, c);
  }
}

void sound_after(Mem& m, Fallback& fb, std::int32_t id, std::uint8_t steal) {
  if (!sound_on(m) || id < 0 || id > 0x83) return;
  const std::int32_t cur = std::int32_t(m.r32(m.g(0x164be0)));
  if (cur < 0 || cur >= 3) {
    sound_by_id(m, fb, id, steal);  // 0x75090
    return;
  }
  m.w32(m.g(0x210d50), m.r32(m.g(0x210d50)) + 1);
  const std::uint32_t r = fb.call(0x276ec, {0xc, m.g(0xf8768), m.g(0xf8752), 0x340});
  m.w32(r, steal);
  m.w32(r + 4, std::uint32_t(id));
  m.w32(r + 8, std::uint32_t(clk(m) + 0x5af));
  const std::uint32_t q = m.g(0x164bf4) + std::uint32_t(std::int32_t(m.r32(m.g(0x164be0)))) * 0x14;
  const std::uint32_t list = list_push_back(m, fb, m.r32(q), r);
  m.w32(m.g(0x164bf4) + std::uint32_t(std::int32_t(m.r32(m.g(0x164be0)))) * 0x14, list);
}

void channel_queues(Mem& m, Fallback& fb) {
  for (std::uint32_t i = 0; i < 3; ++i) {
    Channel c{m, i};
    if (c.queue() == 0) continue;
    if (c.sound() != 0) {
      if (std::uint8_t(fb.call(0x225b8, {c.sound()})) != 0) continue;
      unload_if_loaded(m, fb, c);
    }
    m.w32(c.at(0), 0);
    m.w32(c.at(0xc), 0xffffffffu);
    m.w32(c.at(4), 0xffffffffu);
    if (c.queue() == 0) continue;
    const std::uint32_t r = m.r32(c.queue());
    m.w32(c.at(0x10), list_remove(m, fb, c.queue(), r));  // 0x2b76f
    m.w32(m.g(0x210d50), m.r32(m.g(0x210d50)) - 1);
    const std::uint32_t e = m.g(0x164c4c) + m.r32(r + 4) * 0x14;
    const std::uint32_t cat = m.r32(m.g(0x164c4c) + m.r32(r + 4) * 0x14);
    fb.call(0x27714, {r, m.g(0xf876e), 0x381});  // Free
    if (std::int32_t(m.r32(e + 0xc)) > clk(m)) continue;
    if (sound_busy(m, fb, m.r32(e)) != 0) continue;
    if (m.r32(e + 8) != 0) {
      fb.call(0x226b0, {m.r32(e + 8), m.r32(m.g(0x164c20) + cat * 4)});
      fb.call(0x22350, {m.r32(e + 8), m.r32(m.g(0x102ac4))});
      m.w32(c.at(0), m.r32(e + 8));
      m.w32(c.at(4), 1);
    } else {
      fb.call(0x226b0, {0, m.r32(m.g(0x164c20) + cat * 4)});
      m.w32(c.at(0), fb.call(0x22708, {0, m.r32(e + 4), 0, 0, m.r32(m.g(0x102ac4))}));
      m.w32(c.at(4), 2);
    }
    m.w32(c.at(0xc), cat);
    m.w32(c.at(8), std::uint32_t(clk(m)));
    m.w32(e + 0xc, std::uint32_t(clk(m) + 0x5af));
  }
}

void delayed_sounds(Mem& m, Fallback& fb) {
  std::uint32_t n = m.r32(m.g(0x210d4c));
  while (n != 0) {
    const std::uint32_t r = m.r32(n);
    if (std::int32_t(m.r32(r)) >= clk(m)) {
      n = m.r32(n + 8);
      continue;
    }
    sound_by_id(m, fb, std::int32_t(m.r32(r + 4)), m.r8(r + 8));  // 0x75090
    n = m.r32(n + 8);
    m.w32(m.g(0x210d4c), list_remove(m, fb, m.r32(m.g(0x210d4c)), r));
    fb.call(0x27714, {r, m.g(0xf873c), 0x31a});
  }
}

void engineering_voice(Mem& m, Fallback& fb, std::int32_t mode, std::int32_t level, std::uint32_t t) {
  auto report = [&](std::int32_t line) {
    sound_by_id(m, fb, 0x6b, 0);
    sound_after(m, fb, 0x47, 0);
    if (line >= 0) sound_after(m, fb, line, 0);
  };
  if (t == 1) {
    report(0x4e);
    m.w32(m.g(0x210ae8), 0x1fe);
    m.w32(m.g(0x210df8), 1);
  } else if (t == 3) {
    sound_by_id(m, fb, 0x47, 0);
    sound_after(m, fb, 0x4d, 0);
  } else if (t == 5 || t == 6) {
    report(0x4c);
  } else if (t >= 9 && t <= 0xb) {
    report(0x48);
  } else if (t >= 0xe && t <= 0x10) {
    report(0x4b);
  } else if (t >= 0x13 && t <= 0x15) {
    report(0x49);
  } else if (t >= 0x1d && t <= 0x1f) {
    report(mode == 1 ? 0x4a : -1);
  }
  // (the original's second range, 0x17 <= level and level < 0x1c reversed, can never hold)
  if (level > 0x2f && level <= 0x34) {
    sound_by_id(m, fb, 0x6b, 1);
    sound_by_id(m, fb, mode == 1 ? 0x63 : 0x67, 1);
  } else if (level > 10 && level < 0xe) {
    sound_by_id(m, fb, 0x6b, 1);
    sound_by_id(m, fb, mode == 1 ? 0x65 : 0x69, 1);
  } else if (level <= 0) {
    sound_by_id(m, fb, 0x6b, 1);
    sound_by_id(m, fb, mode == 1 ? 0x66 : 0x6a, 1);
  }
}

void sound_service(Mem& m, Fallback& fb) {
  if (!sound_on(m)) return;
  fb.call(0x234a4, {});  // SoundQueueService
  const std::uint32_t list = m.r32(m.g(0x211380));
  if (list != 0 && m.r32(list + 0xc) != 0 && (m.r8(m.r32(m.r32(m.g(0x211380)) + 0xc) + 0x28) & 0x80) != 0) return;
  if (m.r32(m.g(0x210d50)) != 0) channel_queues(m, fb);  // 0x75451
  if (m.r32(m.g(0x210d4c)) != 0) delayed_sounds(m, fb);  // 0x752e0
}

}  // namespace afu::space
