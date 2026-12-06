// SPDX-License-Identifier: GPL-3.0-or-later
// FVF films (lib/movie.cpp, lib/fvfaudio.cpp): 320x200 at 15 frames a second, 8-bit unsigned
// 22050 Hz mono sound. The picture is kept as a full-size "video" plane and two half-size colour
// planes, built from 4x4 and 8x8 blocks copied (with a brightness change, mirrored or turned) from the
// previous picture. Decoding follows fuzzie's reverse engineering (ScummVM "unity" engine,
// fvf_decoder.cpp, LGPL 2.1), checked against the original's pictures.
#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace afu {

class FvfDecoder {
 public:
  bool open(std::vector<std::uint8_t> file);
  int frame_count() const { return frame_count_; }
  int frame() const { return frame_; }                 // frames decoded so far
  int us_per_frame() const { return us_per_frame_; }  // 66666: 15 a second
  // Decodes the next frame; false at the end (or on broken data). picture_changed tells whether
  // this frame had a picture.
  bool next();
  bool picture_changed() const { return picture_changed_; }
  // The picture as 0xRRGGBB, 320x200.
  const std::vector<std::uint32_t>& rgb() const { return rgb_; }
  // This frame's sound (8-bit unsigned, 22050 Hz mono).
  const std::vector<std::uint8_t>& audio() const { return audio_; }
  std::string error;

 private:
  bool read_block_header();
  bool decode_video(const std::uint8_t* frame, std::size_t len);
  bool decode_data(const std::uint8_t* frame, std::size_t len);
  void setup_tables();

  std::vector<std::uint8_t> file_;
  std::size_t pos_ = 0;
  int frame_count_ = 0, frame_ = 0, us_per_frame_ = 66666;
  int palette_entries_ = 0;
  std::uint32_t block_frames_left_ = 0, block_bytes_left_ = 0;
  bool picture_changed_ = false;
  std::vector<std::uint32_t> rgb_ = std::vector<std::uint32_t>(320 * 200, 0);
  std::vector<std::uint8_t> audio_;

  std::vector<std::uint32_t> block_to_offset_ = std::vector<std::uint32_t>(6000);
  std::vector<std::uint32_t> block_to_status_ = std::vector<std::uint32_t>(6000);
  std::vector<std::uint16_t> block_lookup_ = std::vector<std::uint16_t>(16000);
  std::vector<std::uint8_t> modify_ = std::vector<std::uint8_t>(32768);
  // the pictures are 320 wide; reads may go a little past the visible part, so the planes have room
  std::vector<std::uint8_t> plane_[2], colour_[2];
  int front_ = 0;  // which of the two is the front
  std::uint8_t status_now_ = 2;
  std::array<std::uint8_t, 6000> status_{};
  std::array<std::int16_t, 256> storage_{};
};

}  // namespace afu
