// SPDX-License-Identifier: GPL-3.0-or-later
// Reads the AV1 video of a Matroska file (.mkv, .webm) from start to end, a packet at a time: what the video
// packs need, not a general reader. No sound, no jumping about, no lacing or compressed tracks. Written from
// the published format (RFC 8794 and RFC 9559).
#pragma once
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace afu::enhance {

class MkvReader {
 public:
  // Opens the file and reads up to its first picture; false (see error) if it has no AV1 video.
  bool open(const std::filesystem::path& file);
  // The next packet of the video; false at the end or, with error set, when the file is broken.
  bool next(std::vector<std::uint8_t>& packet);
  std::string error;

 private:
  bool number(std::uint64_t& value, bool keep_marker, bool* unknown = nullptr);
  bool fail(const char* why);
  std::ifstream in_;
  std::uint64_t size_ = 0, at_ = 0;
  std::uint64_t track_ = 0;           // the video's track number (0: not found yet)
  std::uint64_t entry_number_ = 0;    // the track being described
  bool entry_av1_ = false, entry_packed_ = false, packed_ = false, waiting_ = false;
  std::vector<std::uint8_t> first_;   // the first packet, read by open()
  void close_entry();
};

}  // namespace afu::enhance
