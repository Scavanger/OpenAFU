// SPDX-License-Identifier: GPL-3.0-or-later
// See zip_reader.h.
#include "afu/enhance/zip_reader.h"

#include <algorithm>
#include <iterator>
#include <utility>

#include "afu/enhance/video_pack.h"

namespace afu::enhance {
namespace {

std::uint64_t le(const std::uint8_t* p, int bytes) {
  std::uint64_t v = 0;
  for (int i = bytes; i-- > 0;) v = v << 8 | p[i];
  return v;
}

// A member's packed bytes, as bytes or bits.
class Input {
 public:
  Input(std::ifstream& in, std::uint64_t left) : in_(in), left_(left), block_(65536) {}
  // The next bits without taking them (zeros after the end); up to 32.
  std::uint32_t peek(int n) {
    while (bits_ <= 56) {
      if (at_ == end_ && !fill()) break;
      buffer_ |= std::uint64_t(block_[at_++]) << bits_;
      bits_ += 8;
    }
    return std::uint32_t(buffer_ & ((std::uint64_t(1) << n) - 1));
  }
  bool skip(int n) {
    if (n > bits_) return false;
    buffer_ >>= n;
    bits_ -= n;
    return true;
  }
  bool get(int n, std::uint32_t& value) {
    value = peek(n);
    return skip(n);
  }
  void to_byte() { skip(bits_ & 7); }

 private:
  bool fill() {
    const std::size_t want = std::size_t(std::min<std::uint64_t>(left_, block_.size()));
    if (!want || !in_.read(reinterpret_cast<char*>(block_.data()), std::streamsize(want))) return false;
    left_ -= want;
    at_ = 0;
    end_ = want;
    return true;
  }
  std::ifstream& in_;
  std::uint64_t left_;
  std::vector<std::uint8_t> block_;
  std::size_t at_ = 0, end_ = 0;
  std::uint64_t buffer_ = 0;
  int bits_ = 0;
};

// What was unpacked: the last 64 KB stay for the copies, each full round goes out.
class Output {
 public:
  Output(const std::function<bool(const std::uint8_t*, std::size_t)>& sink, std::uint64_t size) : sink_(sink), size_(size), ring_(65536) {}
  bool put(std::uint8_t b) {
    if (total_ == size_) return false;  // more than the member's size
    ring_[std::size_t(total_ & 65535)] = b;
    crc_part_ = std::size_t(total_ & 65535) + 1;
    ++total_;
    return (total_ & 65535) != 0 || flush();
  }
  bool copy(std::uint32_t distance, std::uint32_t length) {
    if (distance > total_) return false;
    while (length--)
      if (!put(ring_[std::size_t((total_ - distance) & 65535)])) return false;
    return true;
  }
  bool finish(std::uint32_t crc) { return total_ == size_ && flush() && crc_ == crc; }

 private:
  bool flush() {
    if (!crc_part_) return true;
    crc_ = crc32({ring_.data(), crc_part_}, crc_);
    return sink_(ring_.data(), std::exchange(crc_part_, 0));
  }
  const std::function<bool(const std::uint8_t*, std::size_t)>& sink_;
  std::uint64_t size_, total_ = 0;
  std::vector<std::uint8_t> ring_;
  std::size_t crc_part_ = 0;  // bytes in the ring not given out yet
  std::uint32_t crc_ = 0;
};

// A Huffman code: codes of up to kFast bits by table, longer ones length by length.
class Code {
 public:
  bool build(const std::uint8_t* lengths, int n) {
    std::fill(std::begin(count_), std::end(count_), 0);
    std::fill(std::begin(fast_), std::end(fast_), std::uint16_t(0));
    for (int i = 0; i < n; ++i) ++count_[lengths[i]];
    const int used = n - count_[0];
    count_[0] = 0;
    int left = 1;
    for (int len = 1; len < 16; ++len) {
      left = left * 2 - count_[len];
      if (left < 0) return false;
    }
    if (left > 0 && used > 1) return false;  // (a single code, or none, may leave some unused)
    int offset[16] = {}, next[16] = {};
    for (int len = 1, code = 0; len < 16; ++len) {
      code = (code + count_[len - 1]) << 1;
      next[len] = code;
      offset[len] = offset[len - 1] + count_[len - 1];
    }
    for (int i = 0; i < n; ++i) {
      const int len = lengths[i];
      if (!len) continue;
      symbol_[offset[len]++] = std::uint16_t(i);
      const int code = next[len]++;
      if (len > kFast) continue;
      int reversed = 0;
      for (int b = 0; b < len; ++b) reversed |= (code >> b & 1) << (len - 1 - b);
      for (int k = reversed; k < 1 << kFast; k += 1 << len) fast_[k] = std::uint16_t(len << 9 | i);
    }
    return true;
  }
  int decode(Input& in) const {  // -1: damaged
    const std::uint32_t bits = in.peek(15);
    if (const int f = fast_[bits & ((1 << kFast) - 1)]) return in.skip(f >> 9) ? f & 511 : -1;
    int code = 0, first = 0, index = 0;
    for (int len = 1; len < 16; ++len) {
      code |= int(bits >> (len - 1) & 1);
      if (code - count_[len] < first) return in.skip(len) ? symbol_[index + (code - first)] : -1;
      index += count_[len];
      first = (first + count_[len]) << 1;
      code <<= 1;
    }
    return -1;
  }

 private:
  static constexpr int kFast = 10;
  int count_[16] = {};
  std::uint16_t symbol_[288] = {};
  std::uint16_t fast_[1 << kFast] = {};
};

bool inflate_block(Input& in, Output& out, const Code& literals, const Code& distances) {
  static constexpr std::uint16_t kLength[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
  static constexpr std::uint8_t kLengthBits[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
  static constexpr std::uint16_t kDistance[] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
  for (;;) {
    int s = literals.decode(in);
    if (s < 0) return false;
    if (s == 256) return true;
    if (s < 256) {
      if (!out.put(std::uint8_t(s))) return false;
      continue;
    }
    s -= 257;
    if (s > 28) return false;
    std::uint32_t more = 0, further = 0;
    if (!in.get(kLengthBits[s], more)) return false;
    const int d = distances.decode(in);
    if (d < 0 || d > 29 || !in.get(d < 4 ? 0 : d / 2 - 1, further)) return false;
    if (!out.copy(kDistance[d] + further, kLength[s] + more)) return false;
  }
}

bool inflate(Input& in, Output& out) {
  std::uint32_t last = 0, kind = 0;
  while (!last) {
    if (!in.get(1, last) || !in.get(2, kind)) return false;
    if (kind == 0) {
      std::uint32_t length = 0, check = 0, b = 0;
      in.to_byte();
      if (!in.get(16, length) || !in.get(16, check) || (length ^ check) != 0xffff) return false;
      while (length--)
        if (!in.get(8, b) || !out.put(std::uint8_t(b))) return false;
    } else if (kind == 1) {
      std::uint8_t lengths[288];
      for (int i = 0; i < 288; ++i) lengths[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
      Code literals, distances;
      literals.build(lengths, 288);
      std::fill(lengths, lengths + 32, std::uint8_t(5));
      distances.build(lengths, 32);
      if (!inflate_block(in, out, literals, distances)) return false;
    } else if (kind == 2) {
      static constexpr int kOrder[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
      std::uint32_t nl = 0, nd = 0, nc = 0, v = 0;
      if (!in.get(5, nl) || !in.get(5, nd) || !in.get(4, nc)) return false;
      const int literal_count = int(nl) + 257, all = literal_count + int(nd) + 1;
      if (literal_count > 286 || nd > 29) return false;
      std::uint8_t lengths[320] = {};
      for (int i = 0; i < int(nc) + 4; ++i) {
        if (!in.get(3, v)) return false;
        lengths[kOrder[i]] = std::uint8_t(v);
      }
      Code code, literals, distances;
      if (!code.build(lengths, 19)) return false;
      std::fill(std::begin(lengths), std::end(lengths), std::uint8_t(0));
      for (int i = 0; i < all;) {
        const int s = code.decode(in);
        if (s < 0) return false;
        if (s < 16) {
          lengths[i++] = std::uint8_t(s);
          continue;
        }
        if (s == 16 && !i) return false;
        const std::uint8_t repeated = s == 16 ? lengths[i - 1] : std::uint8_t(0);
        if (!in.get(s == 16 ? 2 : s == 17 ? 3 : 7, v)) return false;
        int times = int(v) + (s == 18 ? 11 : 3);
        if (i + times > all) return false;
        while (times--) lengths[i++] = repeated;
      }
      if (!lengths[256] || !literals.build(lengths, literal_count) || !distances.build(lengths + literal_count, all - literal_count)) return false;
      if (!inflate_block(in, out, literals, distances)) return false;
    } else {
      return false;
    }
  }
  return true;
}

}  // namespace

bool ZipReader::bytes(std::uint64_t at, std::vector<std::uint8_t>& out, std::size_t count) {
  if (at > size_ || count > size_ - at) return false;
  out.resize(count);
  in_.clear();
  in_.seekg(std::streamoff(at));
  return bool(in_.read(reinterpret_cast<char*>(out.data()), std::streamsize(count)));
}

bool ZipReader::open(const std::filesystem::path& file) {
  members_.clear();
  in_.close();
  in_.clear();
  in_.open(file, std::ios::binary);
  if (!in_) return false;
  in_.seekg(0, std::ios::end);
  const std::streamoff size = in_.tellg();
  if (size < 22) return false;
  size_ = std::uint64_t(size);
  // The end record is the last thing in the file but for a comment of up to 64 KB.
  std::vector<std::uint8_t> tail;
  const std::size_t back = std::size_t(std::min<std::uint64_t>(size_, 22 + 65535));
  if (!bytes(size_ - back, tail, back)) return false;
  std::size_t end = back - 22 + 1;
  do {
    if (!end--) return false;
  } while (le(&tail[end], 4) != 0x06054b50 || end + 22 + le(&tail[end + 20], 2) > back);
  std::uint64_t count = le(&tail[end + 10], 2), length = le(&tail[end + 12], 4), start = le(&tail[end + 16], 4);
  if (count == 0xffff || length == 0xffffffff || start == 0xffffffff) {  // the numbers are in the ZIP64 record
    std::vector<std::uint8_t> r;
    const std::uint64_t at = size_ - back + end;
    if (at < 20 || !bytes(at - 20, r, 20)) return false;
    if (le(&r[0], 4) == 0x07064b50) {
      if (!bytes(le(&r[8], 8), r, 56) || le(&r[0], 4) != 0x06064b50) return false;
      count = le(&r[32], 8);
      length = le(&r[40], 8);
      start = le(&r[48], 8);
    }
  }
  std::vector<std::uint8_t> list;
  if (length > (std::uint64_t(16) << 20) || !bytes(start, list, std::size_t(length))) return false;
  std::size_t at = 0;
  for (std::uint64_t i = 0; i < count; ++i) {
    if (list.size() - at < 46 || le(&list[at], 4) != 0x02014b50) return false;
    const std::uint8_t* p = &list[at];
    const std::size_t name = std::size_t(le(p + 28, 2)), extra = std::size_t(le(p + 30, 2)), comment = std::size_t(le(p + 32, 2));
    if (list.size() - at - 46 < name + extra + comment) return false;
    Member m;
    m.encrypted = (p[8] & 1) != 0;
    m.method = int(le(p + 10, 2));
    m.crc = std::uint32_t(le(p + 16, 4));
    m.packed = le(p + 20, 4);
    m.size = le(p + 24, 4);
    m.header = le(p + 42, 4);
    m.name.assign(reinterpret_cast<const char*>(p + 46), name);
    std::replace(m.name.begin(), m.name.end(), '\\', '/');  // (some old programs' way)
    const std::uint8_t *x = p + 46 + name, *x_end = x + extra;
    while (x_end - x >= 4) {
      const std::size_t id = std::size_t(le(x, 2)), n = std::size_t(le(x + 2, 2));
      x += 4;
      if (n > std::size_t(x_end - x)) break;
      if (id == 1) {  // ZIP64: the numbers that did not fit above, in this order
        const std::uint8_t* v = x;
        for (std::uint64_t* number : {&m.size, &m.packed, &m.header})
          if (*number == 0xffffffff && x + n - v >= 8) {
            *number = le(v, 8);
            v += 8;
          }
      }
      x += n;
    }
    members_.push_back(std::move(m));
    at += 46 + name + extra + comment;
  }
  return true;
}

bool ZipReader::read(const Member& m, const std::function<bool(const std::uint8_t*, std::size_t)>& sink) {
  std::vector<std::uint8_t> h;
  if (m.encrypted || !bytes(m.header, h, 30) || le(&h[0], 4) != 0x04034b50) return false;
  const std::uint64_t start = m.header + 30 + le(&h[26], 2) + le(&h[28], 2);
  if (start > size_ || m.packed > size_ - start) return false;
  in_.seekg(std::streamoff(start));
  Input in(in_, m.packed);
  Output out(sink, m.size);
  if (m.method == 8) {
    if (!inflate(in, out)) return false;
  } else if (m.method == 0 && m.packed == m.size) {
    std::uint32_t b = 0;
    for (std::uint64_t i = 0; i < m.size; ++i)
      if (!in.get(8, b) || !out.put(std::uint8_t(b))) return false;
  } else {
    return false;
  }
  return out.finish(m.crc);
}

}  // namespace afu::enhance
