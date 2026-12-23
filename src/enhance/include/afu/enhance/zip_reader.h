// SPDX-License-Identifier: GPL-3.0-or-later
// Reads a ZIP file's members a block at a time, so that a large video never has to fit into memory. Stored and
// deflated members, ZIP64; no encryption, no split archives. Written from the published formats (PKWARE's
// APPNOTE and RFC 1951). Member names are the file's own and may be anything: never use one as a path unchecked.
#pragma once
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

namespace afu::enhance {

class ZipReader {
 public:
  struct Member {
    std::string name;  // with / between folders
    std::uint64_t size = 0, packed = 0, header = 0;
    std::uint32_t crc = 0;
    int method = 0;
    bool encrypted = false;
  };
  bool open(const std::filesystem::path& file);  // false: no ZIP file, or its list is damaged
  const std::vector<Member>& members() const { return members_; }
  // Gives sink the member's contents in order; false if sink returned false, or if the member is damaged or
  // cannot be unpacked (its CRC is checked at the end, after the last block was given).
  bool read(const Member& member, const std::function<bool(const std::uint8_t*, std::size_t)>& sink);

 private:
  bool bytes(std::uint64_t at, std::vector<std::uint8_t>& out, std::size_t count);
  std::ifstream in_;
  std::uint64_t size_ = 0;
  std::vector<Member> members_;
};

}  // namespace afu::enhance
