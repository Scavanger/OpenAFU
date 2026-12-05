// SPDX-License-Identifier: GPL-3.0-or-later
// Port of the original's sprite script step (0x25029) and its helper 0x24f2f; see afu/sprite/player.h.
#include "afu/sprite/player.h"

#include <cstring>

namespace afu::sprite {

namespace {

constexpr std::uint32_t fourcc(const char (&n)[5]) {
  return std::uint32_t(std::uint8_t(n[0])) << 24 | std::uint32_t(std::uint8_t(n[1])) << 16 |
         std::uint32_t(std::uint8_t(n[2])) << 8 | std::uint32_t(std::uint8_t(n[3]));
}

std::int16_t r16(std::span<const std::uint8_t> s, std::size_t at) { std::int16_t v; std::memcpy(&v, &s[at], 2); return v; }
std::int32_t r32(std::span<const std::uint8_t> s, std::size_t at) { std::int32_t v; std::memcpy(&v, &s[at], 4); return v; }
void w16(std::span<std::uint8_t> s, std::size_t at, std::int32_t v) { std::int16_t x = std::int16_t(v); std::memcpy(&s[at], &x, 2); }
void w32(std::span<std::uint8_t> s, std::size_t at, std::int32_t v) { std::memcpy(&s[at], &v, 4); }

// A size or offset as shown: scaled by +0x98/256 (rounded) when the sprite is scaled.
std::int32_t shown(std::span<const std::uint8_t> s, std::size_t at) {
  const std::int32_t v = r16(s, at);
  return (s[spr::kFlags] & spr::kScaled) ? (v * r32(s, spr::kScale) + 0x80) >> 8 : v;
}

// The sizes on screen from the picture size.
void set_shown_size(std::span<std::uint8_t> s) {
  if (s[spr::kFlags] & spr::kScaled) {
    w16(s, spr::kShownW, shown(s, spr::kFrameW));
    w16(s, spr::kShownH, shown(s, spr::kFrameH));
  } else {
    w16(s, spr::kShownW, r16(s, spr::kFrameW));
    w16(s, spr::kShownH, r16(s, spr::kFrameH));
  }
}

// 0x24f2f: keeps the attached object at the picture's top-left corner and size.
void update_sub(std::span<std::uint8_t> s, SpriteHost& host) {
  std::span<std::uint8_t> sub = host.sub();
  if (sub.empty()) return;
  w32(sub, 0x10, r16(s, spr::kX) - shown(s, spr::kHotX));
  w32(sub, 0x14, r16(s, spr::kY) - shown(s, spr::kHotY));
  if (r32(sub, 0x1c) == -1) {
    if (r16(sub, 0x3e) != -1) w16(sub, 0x3e, r16(s, spr::kShownW));
    if (r16(sub, 0x40) != -1) w16(sub, 0x40, r16(s, spr::kShownH));
  }
}

// The anchor that position blocks move: the secondary one while a secondary picture shows.
std::size_t anchor_x(std::span<const std::uint8_t> s) { return (s[spr::kFlags] & spr::kSecondary) ? spr::kSecX : spr::kX; }

}  // namespace

void step(std::span<std::uint8_t> s, SpriteHost& host) {
  std::uint8_t& flags = s[spr::kFlags];
  std::uint8_t& win = s[spr::kWinFlags];
  std::uint8_t& win2 = s[spr::kWinFlags2];
  std::uint32_t at = std::uint32_t(r32(s, spr::kScript));
  auto store = [&] { w32(s, spr::kScript, std::int32_t(at)); };
  auto next_is_picture = [&] {
    const std::uint32_t n = host.data32(at);
    return n == fourcc("COMP") || n == fourcc("SCOM");
  };
  auto wait_for_picture = [&] {  // the next picture shows at the next update
    w32(s, spr::kWake, host.clock());
    flags |= spr::kWaiting;
    store();
  };
  for (;;) {
    // The walk path starts where the picture's corner is.
    if (std::span<std::uint8_t> path = host.path(); !path.empty()) {
      w16(path, 0, r16(s, spr::kX) - shown(s, spr::kHotX));
      w16(path, 2, r16(s, spr::kY) - shown(s, spr::kHotY));
    }
    const std::uint32_t name = host.data32(at);
    const std::int32_t length = std::int32_t(host.data32(at + 4));
    const std::uint32_t p = at;
    auto arg = [&](int i) { return std::int32_t(host.data32(p + 8 + 4 * std::uint32_t(i))); };

    switch (name) {
      case fourcc("EXIT"):
      case fourcc("PAUS"):
        flags |= spr::kStopped;
        store();
        return;
      case fourcc("TIME"):
        w32(s, spr::kWake, host.clock() + (arg(0) >> 4));
        flags |= spr::kWaiting;
        at += std::uint32_t(length);
        store();
        return;
      case fourcc("RAND"): {
        const std::int32_t r = host.rand() >> 4;
        w32(s, spr::kWake, (arg(1) >> 4) + r % (arg(0) >> 4) + host.clock());
        flags |= spr::kWaiting;
        at += std::uint32_t(length);
        store();
        return;
      }
      case fourcc("OBJS"):
        if (std::span<std::uint8_t> sub = host.sub(); !sub.empty()) sub[8] = host.data8(p + 8);
        at += std::uint32_t(length);
        store();
        return;
      case fourcc("SETI"):
        if (std::span<std::uint8_t> sub = host.sub(); !sub.empty()) w16(sub, 0xc, std::int8_t(host.data8(p + 8)));
        at += std::uint32_t(length);
        store();
        return;
      case fourcc("UNSE"):
      case fourcc("SETF"): {
        const std::int32_t v = arg(0);
        const bool set = name == fourcc("SETF");
        if (v > 0x21) {
          host.fatal(set ? "SETF: flag number too high" : "UNSE: flag number too high");
        } else if (v == 0x20) {
          if (set) win2 |= 2; else win2 &= ~2;
        } else {
          const std::uint32_t bit = 1u << (std::uint32_t(v) & 31);
          w32(s, spr::kFlagBits, std::int32_t(set ? std::uint32_t(r32(s, spr::kFlagBits)) | bit : std::uint32_t(r32(s, spr::kFlagBits)) & ~bit));
        }
        at += std::uint32_t(length);
        break;
      }
      case fourcc("MPOS"):
        w16(s, spr::kMposX, std::int16_t(host.data16(p + 8)));
        w16(s, spr::kMposY, std::int16_t(host.data16(p + 0xc)));
        at += std::uint32_t(length);
        break;
      case fourcc("STAT"):
        win2 &= 0xfe;
        at += std::uint32_t(length);
        store();
        break;
      case fourcc("MASK"):
        win2 |= 4;
        win2 &= 0xfe;
        at += std::uint32_t(length);
        store();
        break;
      case fourcc("BSON"):
        win2 |= 1;
        win2 &= 0xfb;
        at += std::uint32_t(length);
        store();
        break;
      case fourcc("SCOM"): {
        if (r32(s, spr::kMarkFrame) == 0) {
          at += std::uint32_t(length);
          break;
        }
        w16(s, spr::kSecW, host.data16(p + 8));
        w16(s, spr::kSecH, host.data16(p + 0xc));
        if (!(flags & spr::kSecondary)) std::memcpy(&s[spr::kSecX], &s[spr::kX], 4);
        std::memcpy(&s[spr::kX], &s[spr::kMarkX], 8);  // anchor and shown size as marked
        w16(s, spr::kX, r16(s, spr::kX) + shown(s, spr::kMarkHotX));
        w16(s, spr::kY, r16(s, spr::kY) + shown(s, spr::kMarkHotY));
        std::memcpy(&s[spr::kFrameW], &s[spr::kMarkW], 4);
        set_shown_size(s);
        if (std::span<std::uint8_t> path = host.path(); !path.empty()) std::memcpy(&path[4], &s[spr::kShownW], 4);
        flags |= spr::kSecondary;
        win |= 4;
        host.redraw(s);
        if (r32(s, spr::kBuffer) != 0) {
          std::int16_t box[4];
          host.buffer_box(box);
          if (box[2] != r16(s, spr::kMarkW) || box[3] != r16(s, spr::kMarkH) || box[0] != r16(s, spr::kMarkX) ||
              box[1] != r16(s, spr::kMarkY))
            win |= 0x18;
          else
            flags |= spr::kSameBox;
        } else {
          flags |= spr::kSameBox;
        }
        w32(s, spr::kFrameCount, r32(s, spr::kFrameCount) + 1);
        w32(s, spr::kFrame, std::int32_t(p + 0x10));
        at += std::uint32_t(length);
        if (next_is_picture()) {
          wait_for_picture();
          return;
        }
        break;
      }
      case fourcc("COMP"): {
        flags &= ~spr::kSecondary;
        w16(s, spr::kFrameW, host.data16(p + 8));
        w16(s, spr::kFrameH, host.data16(p + 0xc));
        set_shown_size(s);
        if (std::span<std::uint8_t> path = host.path(); !path.empty()) {
          w16(path, 4, r16(s, spr::kShownW));
          w16(path, 6, r16(s, spr::kShownH));
        }
        if (r32(s, spr::kBuffer) != 0) {
          win |= 4;
          std::int16_t box[4];
          host.buffer_box(box);
          if (box[2] != r16(s, spr::kShownW) || box[3] != r16(s, spr::kShownH) || box[0] != r16(s, spr::kX) ||
              box[1] != r16(s, spr::kY))
            win |= 0x18;
        } else {
          win |= 0x14;
        }
        w32(s, spr::kFrameCount, r32(s, spr::kFrameCount) + 1);
        w32(s, spr::kFrame, std::int32_t(p + 0x10));
        at += std::uint32_t(length);
        update_sub(s, host);
        if (next_is_picture()) {
          wait_for_picture();
          return;
        }
        break;
      }
      case fourcc("MARK"):
        w32(s, spr::kMarkFrame, r32(s, spr::kFrame));
        std::memcpy(&s[spr::kMarkX], &s[spr::kX], 8);
        w16(s, spr::kMarkX, r16(s, spr::kMarkX) - shown(s, spr::kHotX));
        w16(s, spr::kMarkY, r16(s, spr::kMarkY) - shown(s, spr::kHotY));
        std::memcpy(&s[spr::kMarkHotX], &s[spr::kHotX], 4);
        std::memcpy(&s[spr::kMarkW], &s[spr::kFrameW], 4);
        at += std::uint32_t(length);
        break;
      case fourcc("JUMP"): {
        const std::int32_t index = arg(0);
        const std::uint32_t table = std::uint32_t(r32(s, spr::kList));
        const std::uint32_t target = host.data32(table + 4 * std::uint32_t(index));
        if (target != 0) {
          at = target + (table - 0xc);  // offsets count from the LIST block
          w32(s, spr::kListIndex, index);
        } else {
          at += std::uint32_t(length);
        }
        const std::size_t x = anchor_x(s);
        w16(s, x, r16(s, x) - shown(s, spr::kHotX));
        w16(s, x + 2, r16(s, x + 2) - shown(s, spr::kHotY));
        if (r16(s, spr::kHotX) != 0 || r16(s, spr::kHotY) != 0) win |= 0x1c;
        w32(s, spr::kFrameCount, 0);
        w16(s, spr::kHotX, 0);
        w16(s, spr::kHotY, 0);
        break;
      }
      case fourcc("DIGI"): {
        if (r32(s, spr::kSound) != 0) host.sound_free(std::uint32_t(r32(s, spr::kSound)));
        if (!host.sound_off())
          w32(s, spr::kSound, std::int32_t(host.sound_from_data(at + 8, length - 8, std::uint32_t(r32(s, spr::kSoundName)))));
        else
          w32(s, spr::kSound, 0);
        at += std::uint32_t(length);
        break;
      }
      case fourcc("SNDF"): {
        std::uint32_t h = std::uint32_t(r32(s, spr::kSound));
        if (h != 0) {
          std::string want;
          for (std::uint32_t k = 0;; ++k) {
            const std::uint8_t c = host.data8(p + 0x10 + k);
            if (!c) break;
            want += char(c);
          }
          if (want != host.sound_name(h)) {
            host.sound_free(h);
            w32(s, spr::kSound, 0);
            h = 0;
          }
        }
        if (!host.sound_off()) {
          if (h == 0) {
            const std::int32_t volume = arg(0) * 0x7fff / 100;
            w32(s, spr::kSound, std::int32_t(host.sound_load(p + 0x10, std::int8_t(host.data8(p + 0xc)), volume)));
          } else {
            host.sound_rewind(h);
            host.sound_play(h, host.sound_volume());
          }
        } else if (h != 0) {
          host.sound_free(h);
          w32(s, spr::kSound, 0);
        }
        at += std::uint32_t(length);
        break;
      }
      case fourcc("PLAY"):
        if (r32(s, spr::kSound) != 0) host.sound_play(std::uint32_t(r32(s, spr::kSound)), host.sound_volume());
        at += std::uint32_t(length);
        break;
      case fourcc("SILE"):
        if (r32(s, spr::kSound) != 0) {
          host.sound_free(std::uint32_t(r32(s, spr::kSound)));
          w32(s, spr::kSound, 0);
        }
        at += std::uint32_t(length);
        break;
      case fourcc("RGBP"):
        host.set_palette(at + 8);
        at += std::uint32_t(length);
        break;
      case fourcc("SNDW"):
        if (host.sound_playing(std::uint32_t(r32(s, spr::kSound)))) {
          w32(s, spr::kWake, host.clock() + 0x12);
          flags |= spr::kWaiting;
          return;  // the script position stays: SNDW runs again
        }
        at += std::uint32_t(length);
        break;
      case fourcc("LIST"): {
        const std::int32_t count = arg(0);
        w32(s, spr::kListCount, count);
        w32(s, spr::kList, std::int32_t(p + 0xc));
        w32(s, spr::kListIndex, -1);
        w32(s, spr::kFrameCount, 0);
        w32(s, spr::kScript, std::int32_t(p + 0xc + 4 * std::uint32_t(count)));
        at += std::uint32_t(count + 3) * 4;
        break;
      }
      case fourcc("POSN"): {
        const std::size_t x = anchor_x(s);
        if (r16(s, x) != arg(0) || r16(s, x + 2) != arg(1)) win |= 0x1c;
        w16(s, x, std::int16_t(host.data16(p + 8)));
        w16(s, x + 2, std::int16_t(host.data16(p + 0xc)));
        at += std::uint32_t(length);
        break;
      }
      case fourcc("RPOS"): {
        w16(s, spr::kHotX, host.data16(p + 8));
        w16(s, spr::kHotY, host.data16(p + 0xc));
        const std::size_t x = anchor_x(s);
        w16(s, x, r16(s, x) + shown(s, spr::kHotX));
        w16(s, x + 2, r16(s, x + 2) + shown(s, spr::kHotY));
        win |= 0x1c;
        at += std::uint32_t(length);
        break;
      }
      case fourcc("MOVE"): {
        // (v * scale + 0x80) / 256, rounded towards zero
        const std::int32_t dx = (arg(0) * r32(s, spr::kScale) + 0x80) / 256;
        const std::int32_t dy = (arg(1) * r32(s, spr::kScale) + 0x80) / 256;
        const std::size_t x = anchor_x(s);
        w16(s, x, dx);
        w16(s, x + 2, dy);
        win |= 0x1c;
        at += std::uint32_t(length);
        break;
      }
      default:  // unknown blocks are skipped
        at += std::uint32_t(length);
        break;
    }
  }
}

}  // namespace afu::sprite
