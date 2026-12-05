// Sprite animation player: a port of the original's per-sprite script step (lib/sprite.cpp, 0x25029,
// with the helper 0x24f2f inlined).
//
// A sprite file is a small program of blocks (afu/sprite.h): pictures (COMP, SCOM), waits (TIME, RAND,
// SNDW), positions (POSN, RPOS, MOVE, MPOS), jumps through a LIST table (LIST, JUMP), sounds (DIGI, SNDF,
// PLAY, SILE), a palette (RGBP) and flags (SETF, UNSE, STAT, MASK, BSON, OBJS, SETI, MARK, EXIT, PAUS).
// step() runs blocks until the sprite must wait (a picture shown, a timer set, the end), exactly as the
// original does.
//
// The sprite's state is kept in the original's layout (an "image" of the 0xb4-byte structure, offsets
// below), so the same code runs on the original game's memory (checked live against the original by the
// shadow harness) and in the native engine. Values that point into sprite data (the script position, the
// current picture, the LIST table, the marked picture) are 32-bit data pointers whose meaning belongs to
// the host: guest addresses in the original's memory, file/offset handles in the native engine.
#pragma once
#include <cstdint>
#include <span>
#include <string>

namespace afu::sprite {

// Offsets in the sprite structure (0xb4 bytes). Names are working names.
namespace spr {
inline constexpr std::size_t kWinFlags = 0x14;     // u8: window flags (0x04 redraw, 0x08/0x10 moved or resized)
inline constexpr std::size_t kWinFlags2 = 0x15;    // u8: 0x01 has its own background box, 0x02 hidden?, 0x04 mask layer
inline constexpr std::size_t kBuffer = 0x34;       // u32: window backing buffer (x,y at +4/+6, w,h at +8/+0xa)
inline constexpr std::size_t kFlagBits = 0x3c;     // u32: bits set/cleared by SETF/UNSE
inline constexpr std::size_t kScript = 0x44;       // data pointer: the next block to run
inline constexpr std::size_t kSoundName = 0x48;    // u32: name for embedded sounds (0: default)
inline constexpr std::size_t kFrameW = 0x4c, kFrameH = 0x4e;   // i16: picture size
inline constexpr std::size_t kX = 0x50, kY = 0x52;             // i16: anchor (picture's bottom centre)
inline constexpr std::size_t kShownW = 0x54, kShownH = 0x56;   // i16: size on screen (scaled)
inline constexpr std::size_t kFrame = 0x58;        // data pointer: the picture shown (block + 0x10)
inline constexpr std::size_t kMposX = 0x64, kMposY = 0x66;     // i16 (MPOS)
inline constexpr std::size_t kSecX = 0x68, kSecY = 0x6a;       // i16: anchor while a secondary picture (SCOM) shows
inline constexpr std::size_t kSecW = 0x6c, kSecH = 0x6e;       // i16: SCOM picture size
inline constexpr std::size_t kHotX = 0x70, kHotY = 0x72;       // i16: offset of the picture from the anchor (RPOS)
inline constexpr std::size_t kMarkX = 0x74, kMarkY = 0x76, kMarkShownW = 0x78, kMarkShownH = 0x7a;  // i16 (MARK)
inline constexpr std::size_t kMarkW = 0x7c, kMarkH = 0x7e;     // i16 (MARK)
inline constexpr std::size_t kMarkHotX = 0x80, kMarkHotY = 0x82;  // i16 (MARK)
inline constexpr std::size_t kMarkFrame = 0x84;    // data pointer: the picture shown when MARK ran
inline constexpr std::size_t kList = 0x88;         // data pointer: LIST table (block + 0xc)
inline constexpr std::size_t kListIndex = 0x8c;    // i32: the last JUMP index (-1 none)
inline constexpr std::size_t kFrameCount = 0x90;   // i32: pictures shown since the last JUMP/LIST
inline constexpr std::size_t kListCount = 0x94;    // i32
inline constexpr std::size_t kScale = 0x98;        // i32: size in 1/256 when flag kScaled is set
inline constexpr std::size_t kWake = 0x9c;         // i32: game clock at which to continue
inline constexpr std::size_t kSound = 0xa0;        // u32: sound handle (0 none)
inline constexpr std::size_t kSub = 0xa4;          // u32: attached object (OBJS/SETI write into it)
inline constexpr std::size_t kPath = 0xb0;         // u32: walk path (start point and size are kept up to date)
inline constexpr std::size_t kSize = 0xb4;
// flags at +0x38
inline constexpr std::size_t kFlags = 0x38;
inline constexpr std::uint8_t kVisible = 0x01, kScaled = 0x02, kStopped = 0x04, kSecondary = 0x10, kWaiting = 0x20,
                              kSameBox = 0x80;
}  // namespace spr

// Services the player needs. Data pointers are the host's (see above).
class SpriteHost {
 public:
  virtual ~SpriteHost() = default;
  virtual std::uint8_t data8(std::uint32_t p) = 0;
  virtual std::uint32_t data32(std::uint32_t p) = 0;
  std::int16_t data16(std::uint32_t p) { return std::int16_t(data8(p) | data8(p + 1) << 8); }
  virtual std::int32_t clock() = 0;                  // game clock (0x159554)
  virtual std::int32_t rand() = 0;                   // Watcom rand() (0xb1b57)
  virtual bool sound_off() = 0;                      // global 0x189538
  virtual std::int32_t sound_volume() = 0;           // 0x124dc (global 0x102ac4)
  virtual void sound_free(std::uint32_t h) = 0;                                        // 0x221b8
  virtual std::uint32_t sound_from_data(std::uint32_t data, std::int32_t length, std::uint32_t name) = 0;  // 0x239d8 (name 0: the default)
  virtual std::string sound_name(std::uint32_t h) = 0;                                 // 0x2232c
  virtual std::uint32_t sound_load(std::uint32_t name, std::int32_t channel, std::int32_t volume) = 0;  // 0x22708(0, name, channel, 0, volume)
  virtual void sound_rewind(std::uint32_t h) = 0;                                      // 0x22474
  virtual void sound_play(std::uint32_t h, std::int32_t volume) = 0;                   // 0x22350
  virtual bool sound_playing(std::uint32_t h) = 0;                                     // 0x225b8
  virtual void set_palette(std::uint32_t data) = 0;                                    // 0x14874(data, 0x100, 0, 0)
  virtual void redraw(std::span<std::uint8_t> sprite) = 0;                             // 0x1b2e2(sprite, 4, sprite + 0x20, 0)
  virtual void fatal(const char* what) = 0;                                            // must not return
  // The attached object (spr::kSub, 0x44 bytes) and the walk path (spr::kPath, 8 bytes); empty if none.
  virtual std::span<std::uint8_t> sub() = 0;
  virtual std::span<std::uint8_t> path() = 0;
  // The window backing buffer's box (x, y, w, h) when spr::kBuffer is set.
  virtual void buffer_box(std::int16_t box[4]) = 0;
};

// Runs the sprite's script until it waits. `s` is the sprite structure image (spr::kSize bytes).
void step(std::span<std::uint8_t> s, SpriteHost& host);

}  // namespace afu::sprite
