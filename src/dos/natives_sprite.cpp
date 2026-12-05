// SPDX-License-Identifier: GPL-3.0-or-later
// The native sprite animation player (afu/sprite/player.h) on the original game's memory: stands in
// for the sprite script step 0x25029, checked against it by the shadow harness.
#include <array>
#include <vector>

#include "afu/dos/natives_script.h"
#include "afu/sprite/player.h"

namespace afu::dos {

namespace {

constexpr uint32_t kClock = 0x159554;      // game clock
constexpr uint32_t kRandState = 0x1687f4;  // Watcom rand() state
constexpr uint32_t kSoundOff = 0x189538;   // non-zero: sprites do not make sounds
constexpr uint32_t kVolume = 0x102ac4;     // returned by 0x124dc
constexpr uint32_t kDefaultSoundName = 0xf1e94;

class GuestSpriteHost : public sprite::SpriteHost {
 public:
  GuestSpriteHost(NativeCall& c, uint32_t obj) : c_(c), obj_(obj) {
    for (uint32_t k = 0; k < sprite::spr::kSize; ++k) image_[k] = c_.mem.r8(obj_ + k);
    before_ = image_;
    read_parts();
  }
  std::span<uint8_t> image() { return image_; }

  // The sprite structure, attached object and path go into memory when the step ends and around
  // every call to an original function (which may read or change them).
  void write_back() {
    for (uint32_t k = 0; k < sprite::spr::kSize; ++k)
      if (image_[k] != before_[k]) c_.mem.w8(obj_ + k, image_[k]);
    before_ = image_;
    if (sub_addr_)
      for (uint32_t k = 0; k < sub_.size(); ++k)
        if (sub_[k] != sub_before_[k]) c_.mem.w8(sub_addr_ + k, sub_[k]);
    sub_before_ = sub_;
    if (path_addr_)
      for (uint32_t k = 0; k < path_.size(); ++k)
        if (path_[k] != path_before_[k]) c_.mem.w8(path_addr_ + k, path_[k]);
    path_before_ = path_;
  }

  uint8_t data8(uint32_t p) override { return c_.mem.r8(p); }
  uint32_t data32(uint32_t p) override { return c_.mem.r32(p); }
  int32_t clock() override { return int32_t(c_.mem.r32(c_.at(kClock))); }
  int32_t rand() override {
    const uint32_t at = c_.at(kRandState);
    const uint32_t state = c_.mem.r32(at) * 0x41c64e6du + 0x3039u;
    c_.mem.w32(at, state);
    return int32_t((state >> 16) & 0x7fff);
  }
  bool sound_off() override { return c_.mem.r32(c_.at(kSoundOff)) != 0; }
  int32_t sound_volume() override { return int32_t(c_.mem.r32(c_.at(kVolume))); }
  void sound_free(uint32_t h) override { call(0x221b8, {h}); }
  uint32_t sound_from_data(uint32_t data, int32_t length, uint32_t name) override {
    return call(0x239d8, {data, uint32_t(length), name ? name : c_.at(kDefaultSoundName)});
  }
  std::string sound_name(uint32_t h) override {
    const uint32_t p = call(0x2232c, {h});
    std::string s;
    for (uint32_t k = 0; p && k < 256; ++k) {
      const uint8_t ch = c_.mem.r8(p + k);
      if (!ch) break;
      s += char(ch);
    }
    return s;
  }
  uint32_t sound_load(uint32_t name, int32_t channel, int32_t volume) override {
    return call(0x22708, {0, name, uint32_t(channel), 0, uint32_t(volume)});
  }
  void sound_rewind(uint32_t h) override { call(0x22474, {h}); }
  void sound_play(uint32_t h, int32_t volume) override { call(0x22350, {h, uint32_t(volume)}); }
  bool sound_playing(uint32_t h) override { return (call(0x225b8, {h}) & 0xff) != 0; }
  void set_palette(uint32_t data) override { call(0x14874, {data, 0x100, 0, 0}); }
  void redraw(std::span<uint8_t>) override { call(0x1b2e2, {obj_, 4, obj_ + 0x20, 0}); }
  void fatal(const char* what) override { throw NotHandled{std::string("sprite: ") + what}; }
  std::span<uint8_t> sub() override { return sub_addr_ ? std::span<uint8_t>(sub_) : std::span<uint8_t>(); }
  std::span<uint8_t> path() override { return path_addr_ ? std::span<uint8_t>(path_) : std::span<uint8_t>(); }
  void buffer_box(int16_t box[4]) override {
    const uint32_t b = c_.mem.r32(obj_ + sprite::spr::kBuffer);
    for (int i = 0; i < 4; ++i) box[i] = int16_t(c_.mem.r16(b + 4 + 2 * uint32_t(i)));
  }

 private:
  uint32_t call(uint32_t address, const std::vector<uint32_t>& args) {
    write_back();
    const uint32_t r = c_.call(address, args);
    for (uint32_t k = 0; k < sprite::spr::kSize; ++k) image_[k] = c_.mem.r8(obj_ + k);
    before_ = image_;
    read_parts();
    return r;
  }
  void read_parts() {
    sub_addr_ = c_.mem.r32(obj_ + sprite::spr::kSub);
    if (sub_addr_)
      for (uint32_t k = 0; k < sub_.size(); ++k) sub_[k] = c_.mem.r8(sub_addr_ + k);
    sub_before_ = sub_;
    path_addr_ = c_.mem.r32(obj_ + sprite::spr::kPath);
    if (path_addr_)
      for (uint32_t k = 0; k < path_.size(); ++k) path_[k] = c_.mem.r8(path_addr_ + k);
    path_before_ = path_;
  }
  NativeCall& c_;
  uint32_t obj_;
  std::array<uint8_t, sprite::spr::kSize> image_{}, before_{};
  uint32_t sub_addr_ = 0, path_addr_ = 0;
  std::array<uint8_t, 0x44> sub_{}, sub_before_{};
  std::array<uint8_t, 8> path_{}, path_before_{};
};

}  // namespace

// SpriteStep (0x25029): one sprite's animation script until it waits.
uint64_t native_sprite_step(NativeCall& c) {
  GuestSpriteHost host(c, c.arg(0));
  sprite::step(host.image(), host);
  host.write_back();
  return 0;
}

}  // namespace afu::dos
