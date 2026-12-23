// SPDX-License-Identifier: GPL-3.0-or-later
// See mkv_reader.h.
#include "afu/enhance/mkv_reader.h"

namespace afu::enhance {
namespace {
// element numbers, with their marker bits, as the format's tables give them
constexpr std::uint64_t kEbml = 0x1a45dfa3, kSegment = 0x18538067, kCluster = 0x1f43b675, kTracks = 0x1654ae6b, kTrackEntry = 0xae,
                        kTrackNumber = 0xd7, kCodec = 0x86, kEncodings = 0x6d80, kSimpleBlock = 0xa3, kBlockGroup = 0xa0, kBlock = 0xa1;
constexpr std::uint64_t kLargest = std::uint64_t(64) << 20;  // no packet of a film is near this
}  // namespace

bool MkvReader::fail(const char* why) {
  error = why;
  return false;
}

// A number of variable length: the leading zero bits of its first byte say how many bytes follow.
bool MkvReader::number(std::uint64_t& value, bool keep_marker, bool* unknown) {
  const int first = in_.get();
  if (first < 0) return false;
  ++at_;
  int length = 1;
  while (length <= 8 && !(first & (0x100 >> length))) ++length;
  if (length > (keep_marker ? 4 : 8)) return fail("broken element");
  value = std::uint64_t(keep_marker ? first : first & ((0x100 >> length) - 1));
  bool ones = (first & ((0x100 >> length) - 1)) == (0x100 >> length) - 1;
  for (int i = 1; i < length; ++i) {
    const int b = in_.get();
    if (b < 0) return fail("the file ends early");
    ++at_;
    value = value << 8 | std::uint64_t(b);
    ones = ones && b == 0xff;
  }
  if (unknown) *unknown = ones;
  return true;
}

void MkvReader::close_entry() {
  if (!track_ && entry_av1_ && entry_number_) {
    track_ = entry_number_;
    packed_ = entry_packed_;
  }
  entry_number_ = 0;
  entry_av1_ = entry_packed_ = false;
}

bool MkvReader::open(const std::filesystem::path& file) {
  *this = MkvReader{};
  in_.open(file, std::ios::binary);
  if (!in_) return fail("cannot be opened");
  in_.seekg(0, std::ios::end);
  size_ = std::uint64_t(in_.tellg());
  in_.seekg(0);
  std::uint64_t id = 0, length = 0;
  if (!number(id, true) || id != kEbml || !number(length, false) || length > size_ - at_) return fail("not a Matroska file");
  at_ += length;
  in_.seekg(std::streamoff(at_));
  if (!next(first_)) {
    if (error.empty()) error = "it holds no AV1 video";
    return false;
  }
  waiting_ = true;
  return true;
}

bool MkvReader::next(std::vector<std::uint8_t>& packet) {
  if (waiting_) {
    waiting_ = false;
    packet = std::move(first_);
    return true;
  }
  if (!error.empty()) return false;
  // The file is a tree. Elements that hold what is needed are entered, all others stepped over, so it does not
  // matter where one ends (nor that a live recording does not say).
  while (at_ < size_) {
    std::uint64_t id = 0, length = 0;
    bool unknown = false;
    if (!number(id, true) || !number(length, false, &unknown)) return error.empty() ? fail("the file ends early") : false;
    if (id == kSegment || id == kCluster || id == kTracks || id == kTrackEntry || id == kBlockGroup) {
      if (id == kTrackEntry || id == kCluster) close_entry();
      if (id == kCluster && !track_) return fail("it holds no AV1 video");
      if (id == kCluster && packed_) return fail("its video track is compressed or encrypted");
      continue;
    }
    if (unknown || length > size_ - at_) return fail("the file ends early");
    const std::uint64_t end = at_ + length;
    if (id == kTrackNumber && length <= 8) {
      entry_number_ = 0;
      for (std::uint64_t i = 0; i < length; ++i) entry_number_ = entry_number_ << 8 | std::uint64_t(in_.get() & 0xff);
    } else if (id == kCodec && length <= 64) {
      std::string codec(std::size_t(length), '\0');
      in_.read(codec.data(), std::streamsize(length));
      entry_av1_ = codec.substr(0, codec.find('\0')) == "V_AV1";
    } else if (id == kEncodings) {
      entry_packed_ = true;
    } else if (id == kSimpleBlock || id == kBlock) {
      std::uint64_t track = 0;
      if (!number(track, false)) return error.empty() ? fail("the file ends early") : false;
      if (track == track_) {
        std::uint8_t head[3] = {};  // the time in its cluster (not needed: pictures come in order) and flags
        if (end < at_ + 3 || !in_.read(reinterpret_cast<char*>(head), 3)) return fail("broken picture");
        if (head[2] & 6) return fail("its pictures are laced");
        const std::uint64_t bytes = end - at_ - 3;
        if (!bytes || bytes > kLargest) return fail("broken picture");
        packet.resize(std::size_t(bytes));
        if (!in_.read(reinterpret_cast<char*>(packet.data()), std::streamsize(bytes))) return fail("the file ends early");
        at_ = end;
        return true;
      }
    }
    at_ = end;
    in_.seekg(std::streamoff(at_));
  }
  return false;
}

}  // namespace afu::enhance
