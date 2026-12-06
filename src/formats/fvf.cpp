// SPDX-License-Identifier: GPL-3.0-or-later
// FVF film decoding. The block decoder is a port of fuzzie's fvf_decoder.cpp (ScummVM "unity"
// engine, GNU LGPL 2.1 or later), kept close to it so the two can be compared.
#include "afu/fvf.h"

#include <algorithm>
#include <cstring>

namespace afu {
namespace {

constexpr std::size_t kPlane = 64000 + 16384;  // room for reads past the visible part

std::uint16_t u16(const std::uint8_t* p) { return std::uint16_t(p[0] | p[1] << 8); }
std::uint32_t u32(const std::uint8_t* p) { return std::uint32_t(p[0] | p[1] << 8 | p[2] << 16) | std::uint32_t(p[3]) << 24; }

const std::uint8_t kT1x[16] = {0, 4, 0, 4, 8, 12, 8, 12, 0, 4, 0, 4, 8, 12, 8, 12};
const std::uint8_t kT1y[16] = {0, 0, 4, 4, 0, 0, 4, 4, 8, 8, 12, 12, 8, 8, 12, 12};
const std::uint8_t kT2x[16] = {0, 1, 0, 1, 2, 3, 2, 3, 0, 1, 0, 1, 2, 3, 2, 3};
const std::uint8_t kT2y[16] = {0, 0, 1, 1, 0, 0, 1, 1, 2, 2, 3, 3, 2, 2, 3, 3};

void offsets(std::vector<std::uint32_t>& v, std::size_t& n, unsigned counter, unsigned width, unsigned size, unsigned count,
             unsigned base, bool halved) {
  unsigned many = width / size;
  if (halved) many /= 2;
  for (unsigned i = 0; i < many; ++i)
    for (unsigned j = 0; j < count && n < v.size(); ++j) v[n++] = base + i * size + kT1x[j] + (counter + kT1y[j]) * width;
}

void statuses(std::vector<std::uint32_t>& v, std::size_t& n, unsigned counter, unsigned width, unsigned size, unsigned count,
              unsigned base, bool halved) {
  unsigned many = width / (size * 4);
  if (halved) many /= 2;
  for (unsigned i = 0; i < many; ++i)
    for (unsigned j = 0; j < count && n < v.size(); ++j) v[n++] = base + i * size + kT2x[j] + ((kT2y[j] + counter / 4) * width) / 4;
}

}  // namespace

void FvfDecoder::setup_tables() {
  storage_.fill(0);
  status_now_ = 2;
  status_.fill(0);
  for (auto& p : plane_) p.assign(kPlane, 0xab);
  for (auto& p : colour_) p.assign(kPlane, 0xab);
  front_ = 0;
  std::size_t a = 0;
  for (int i = -64; i < 64; ++i)
    for (unsigned b = 0; b < 256; ++b) modify_[a++] = std::uint8_t(std::clamp(4 * i + int((3 * b + 2) >> 2), 0, 255));
  std::size_t n = 0;
  unsigned c;
  for (c = 0; c < 192; c += 16) offsets(block_to_offset_, n, c, 320, 16, 16, 0, false);
  offsets(block_to_offset_, n, c, 320, 16, 8, 0, false);
  for (c = 0; c < 96; c += 8) offsets(block_to_offset_, n, c, 320, 16, 8, 0, true);
  offsets(block_to_offset_, n, c, 320, 8, 2, 0, true);
  for (c = 0; c < 96; c += 8) offsets(block_to_offset_, n, c, 320, 16, 8, 160, true);
  offsets(block_to_offset_, n, c, 320, 8, 2, 160, true);
  n = 0;
  for (c = 0; c < 192; c += 16) statuses(block_to_status_, n, c, 320, 4, 16, 0, false);
  statuses(block_to_status_, n, c, 320, 4, 8, 0, false);
  for (c = 200; c < 296; c += 8) statuses(block_to_status_, n, c, 320, 4, 8, 0, true);
  statuses(block_to_status_, n, c, 320, 2, 2, 0, true);
  for (c = 200; c < 296; c += 8) statuses(block_to_status_, n, c, 320, 4, 8, 40, true);
  statuses(block_to_status_, n, c, 320, 2, 2, 40, true);
  for (unsigned x = 0; x < 320; x += 2)
    for (unsigned y = 0; y < 200; y += 2) block_lookup_[(x + 160 * y) / 2] = std::uint16_t(x + 320 * y);
}

bool FvfDecoder::open(std::vector<std::uint8_t> file) {
  file_ = std::move(file);
  error.clear();
  if (file_.size() < 0x60 || std::memcmp(file_.data(), "FVF ", 4) != 0) { error = "not an FVF file"; return false; }
  const std::uint32_t data_offset = u32(&file_[16]);
  const std::uint32_t header_offset = u32(&file_[24]);
  if (header_offset + 0x2c > file_.size() || data_offset >= file_.size()) { error = "bad offsets"; return false; }
  const std::uint8_t* h = &file_[header_offset];
  const int bpp = u16(h + 4), width = u16(h + 6), height = u16(h + 8);
  us_per_frame_ = int(u32(h + 10));
  frame_count_ = int(u32(h + 18));
  palette_entries_ = h[28];
  if (bpp != 16 || width != 320 || height != 200 || us_per_frame_ <= 0) { error = "unexpected picture format"; return false; }
  setup_tables();
  frame_ = 0;
  pos_ = data_offset;
  return read_block_header();
}

bool FvfDecoder::read_block_header() {
  if (pos_ + 16 > file_.size()) return false;
  const std::uint8_t* b = &file_[pos_];
  if (u16(b) != 0x10) { error = "bad block"; return false; }
  block_frames_left_ = u16(b + 2);
  const std::uint32_t size = u32(b + 8);
  block_bytes_left_ = size >= 0x10 ? size - 0x10 : 0;
  pos_ += 16;
  return true;
}

bool FvfDecoder::next() {
  picture_changed_ = false;
  audio_.clear();
  if (frame_ + 1 >= frame_count_) return false;
  ++frame_;
  if (!block_frames_left_) {
    pos_ += block_bytes_left_;
    if (!read_block_header()) return false;
  }
  if (pos_ + 0x18 > file_.size()) return false;
  const std::uint8_t* f = &file_[pos_];
  const std::uint16_t header = u16(f), length = u16(f + 2);
  const std::uint32_t video = u32(f + 6), palette = u32(f + 10), sound = u32(f + 14);
  if (header != 0x18 || pos_ + length > file_.size()) { error = "bad frame"; return false; }
  std::size_t at = header;
  if (video) {
    const std::uint16_t n = u16(f + at);
    at += 2;
    if (at + n > length) { error = "bad picture"; return false; }
    if (!decode_video(f + at, n)) return false;
    picture_changed_ = true;
    at += n;
  }
  if (palette) at += std::size_t(palette_entries_) * 3;  // for 256-colour screens; not used here
  if (sound) {
    const std::uint32_t n = u32(f + at);
    at += 4;
    if (at + n > length) { error = "bad sound"; return false; }
    audio_.assign(f + at, f + at + n);
    at += n;
  }
  pos_ += length;
  --block_frames_left_;
  block_bytes_left_ -= std::min<std::uint32_t>(block_bytes_left_, length);
  return true;
}

bool FvfDecoder::decode_video(const std::uint8_t* frame, std::size_t len) {
  if (len < 6) return false;
  const std::uint16_t flags = u16(frame + 2);
  if (flags & 8) { error = "frame flag 8"; return false; }
  int shown = front_;  // the previous picture's planes
  if (!decode_data(frame, len)) return false;
  if (flags & 1) {  // a key frame: decoded again until it has built itself up
    shown = front_;
    for (int i = 0; i < 15; ++i)
      if (!decode_data(frame, len)) return false;
  }
  const std::uint8_t* src = plane_[shown].data();
  const std::uint8_t* col = colour_[shown].data();
  std::size_t i = 0;
  for (int by = 0; by < 50; ++by) {
    for (int bx = 0; bx < 80; ++bx) {
      if (status_[i] != 0xf) {  // 0xf: picture and colour both unchanged
        for (int j = 0; j < 4; ++j) {
          const std::uint8_t* s = src + j * 320;
          const std::uint8_t* c = col + (j > 1 ? 320 : 0);
          std::uint32_t* out = &rgb_[std::size_t(by * 4 + j) * 320 + std::size_t(bx * 4)];
          for (int k = 0; k < 2; ++k) {
            const std::uint32_t red = c[k], blue = c[k + 160];
            out[2 * k] = red << 16 | std::uint32_t(s[2 * k]) << 8 | blue;
            out[2 * k + 1] = red << 16 | std::uint32_t(s[2 * k + 1]) << 8 | blue;
          }
        }
      }
      ++i;
      src += 4;
      col += 2;
    }
    src += 320 * 3;
    col += 160 * 3;
  }
  status_now_ = (flags & 4) ? 3 : 2;
  return true;
}

bool FvfDecoder::decode_data(const std::uint8_t* frame, std::size_t len) {
  const std::uint16_t flags = u16(frame + 2);
  // the new picture goes into the front planes, built from the back ones; then they swap
  const int front = front_, back = 1 - front_;
  if (flags & 5) front_ = back;
  std::uint8_t* fr = plane_[std::size_t(front)].data();
  std::uint8_t* bk = plane_[std::size_t(back)].data();
  const std::uint8_t* d = frame + 6;
  const std::uint8_t* end = frame + len;
  std::uint16_t n = u16(frame + 4);
  for (std::size_t k = 0; n-- && d + 2 <= end; ++k, d += 2)
    if (k < storage_.size()) storage_[k] = std::int16_t(u16(d));

  auto in_range = [&](std::size_t off) { return off + 320 * 3 + 4 <= kPlane; };
  auto status_at = [&](std::uint32_t id) -> std::uint8_t& { return status_[std::min<std::size_t>(block_to_status_[id], status_.size() - 1)]; };
  // a 4x4 block from a 2-pixel grid of the back picture with a brightness change, mirrored by type 0..3
  auto copy4 = [&](unsigned type, std::uint32_t info, std::uint32_t id) {
    const std::uint32_t modifier = (info << 5) & 0x7f00;
    const std::uint32_t src_block = (info >> 9) & 0x7ffe;
    const std::size_t from = block_lookup_[std::min<std::size_t>(src_block / 2, block_lookup_.size() - 1)];
    const std::size_t to = block_to_offset_[id];
    if (!in_range(to) || from + 640 * 3 + 8 > kPlane) return false;
    for (unsigned i = 0; i < 4; ++i) {
      std::uint8_t* out = fr + to + 320 * i;
      std::size_t s = from;
      switch (type) {
        case 0: s += 640 * i; break;
        case 1: s += 640 * i + 6; break;
        case 2: s += 640 * (3 - i); break;
        default: s += 640 * (3 - i) + 6; break;
      }
      for (unsigned j = 0; j < 4; ++j) {
        *out++ = modify_[modifier + bk[s]];
        if (type == 0 || type == 2) s += 2;
        else s -= 2;
      }
    }
    return true;
  };
  auto keep4 = [&](std::uint32_t id) {  // the block stays as it was
    std::size_t at = block_to_offset_[id];
    if (!in_range(at)) return;
    for (unsigned i = 0; i < 4; ++i) std::memcpy(fr + at + 320 * i, bk + at + 320 * i, 4);
  };
  auto move4 = [&](std::uint32_t id, int delta) {  // the block from elsewhere in the back picture
    const std::size_t to = block_to_offset_[id];
    const long from = long(to) + delta;
    if (!in_range(to) || from < 0 || !in_range(std::size_t(from))) return;
    for (unsigned i = 0; i < 4; ++i) std::memcpy(fr + to + 320 * i, bk + std::size_t(from) + 320 * i, 4);
  };
  auto raw4 = [&](std::uint32_t id) {  // 16 bytes follow
    const std::size_t to = block_to_offset_[id];
    if (d + 16 > end) return false;
    if (in_range(to))
      for (unsigned i = 0; i < 4; ++i) std::memcpy(fr + to + 320 * i, d + 4 * i, 4);
    d += 16;
    return true;
  };

  std::uint32_t id = 0, limit = 4000;
  bool pass1 = true;
  while (pass1 || id < limit) {
    if (d >= end) { error = "picture data ends early"; return false; }
    if (id >= limit) {  // the colour planes
      fr = colour_[std::size_t(front)].data();
      bk = colour_[std::size_t(back)].data();
      limit = 6000;
      pass1 = false;
      continue;
    }
    const unsigned type = *d & 7;
    switch (type) {
      case 0: case 1: case 2: case 3: {
        if (d + 4 > end) return false;
        const std::uint32_t info = u32(d);
        d += 3;
        if (!copy4(type, info, id)) return false;
        status_at(id++) = 0;
        break;
      }
      case 4: case 7: {
        unsigned count;
        if (type == 4) {
          count = (*d >> 3) & 0x1f;
          ++d;
        } else {
          const unsigned sub = (*d & 0x78) >> 3;
          if (sub < 8) {  // an 8x8 block from a 2-pixel grid, mirrored or turned, maybe with one 4x4 block more
            if (d + 4 > end) return false;
            std::uint32_t modifier = d[1];
            std::uint16_t src_block = u16(d + 2);
            d += 4;
            const bool more = modifier & 0x80;
            modifier = (modifier << 8) & 0x7f00;
            const unsigned more_at = more ? (src_block >> 8) >> 6 : 0;
            src_block &= 0x3fff;
            const std::size_t from = block_lookup_[std::min<std::size_t>(src_block, block_lookup_.size() - 1)];
            const std::size_t to = block_to_offset_[std::min<std::uint32_t>(id, 5999)];
            if (!in_range(to + 320 * 4) || from + 640 * 7 + 16 > kPlane) return false;
            for (unsigned i = 0; i < 8; ++i) {
              std::size_t s = from;
              switch (sub) {
                case 0: s += 640 * i; break;
                case 1: s += 640 * i + 14; break;
                case 2: s += 640 * (7 - i); break;
                case 3: s += 640 * (7 - i) + 14; break;
                case 4: s += 2 * i; break;
                case 5: s += 2 * (7 - i); break;
                case 6: s += 640 * 7 + 2 * i; break;
                default: s += 640 * 7 + 2 * (7 - i); break;
              }
              std::uint8_t* out = fr + to + 320 * i;
              for (unsigned j = 0; j < 8; ++j) {
                *out++ = modify_[modifier + bk[s]];
                switch (sub) {
                  case 0: case 2: s += 2; break;
                  case 1: case 3: s -= 2; break;
                  case 4: case 5: s += 640; break;
                  default: s -= 640; break;
                }
              }
            }
            const std::size_t st = block_to_status_[std::min<std::uint32_t>(id, 5999)];
            for (std::size_t o : {st, st + 1, st + 80, st + 81})
              if (o < status_.size()) status_[o] = 0;
            if (more) {
              const std::uint32_t inner = std::min<std::uint32_t>(id + more_at, 5999);
              const unsigned t = *d & 7;
              if (t <= 3) {
                if (d + 4 > end) return false;
                const std::uint32_t info = u32(d);
                d += 3;
                if (!copy4(t, info, inner)) return false;
              } else if (t == 4) {
                ++d;
                status_at(inner) |= status_now_;
                keep4(inner);
              } else if (t == 5) {
                const unsigned k = (*d >> 3) & 0x1f;  // a byte offset into the storage words (as the original)
                ++d;
                std::int16_t delta;
                std::memcpy(&delta, reinterpret_cast<const std::uint8_t*>(storage_.data()) + k, 2);
                move4(inner, delta);
              } else if (t == 6) {
                ++d;
                if (!raw4(inner)) return false;
              } else {
                error = "unknown inner block";
                return false;
              }
              if (t != 4 && t != 5) status_at(inner) = 0;
            }
            id += 4;
            break;
          }
          if (sub == 12) {  // a long run of unchanged blocks
            if (d + 3 > end) return false;
            std::uint32_t info = (u32(d) & 0xffffff) >> 8;
            if (*d & 0x80) {
              d += 3;
              info += 0x120;
            } else {
              info &= 0xff;
              d += 2;
              info += 0x20;
            }
            count = info;
          } else {
            error = "unknown block type";
            return false;
          }
        }
        for (unsigned j = 0; j < count + 1 && id < limit; ++j, ++id) {
          std::uint8_t& s = status_at(id);
          if (s & 2) s = 3;  // already shown
          else {
            s = status_now_;
            keep4(id);
          }
        }
        break;
      }
      case 5: {
        const std::int16_t delta = storage_[(*d >> 4) & 0xf];
        unsigned count = 0;
        if ((*d >> 3) & 1) {
          if (d + 2 > end) return false;
          count = unsigned(d[1]) + 1;
          d += 2;
        } else {
          ++d;
        }
        for (unsigned j = 0; j < count + 1 && id < limit; ++j) {
          move4(id, delta);
          status_at(id++) = 0;
        }
        break;
      }
      case 6: {
        ++d;
        if (!raw4(id)) return false;
        status_at(id++) = 0;
        break;
      }
    }
  }
  // the colour blocks' state goes to the picture blocks they cover (bits 0/1 to bits 2/3)
  std::size_t in = 4000, out = 0;
  for (int i = 0; i < 25; ++i) {
    for (int j = 0; j < 40; ++j) {
      const std::uint8_t x = std::uint8_t((status_[in] & status_[in + 40]) << 2);
      status_[out] |= x;
      status_[out + 1] |= x;
      status_[out + 80] |= x;
      status_[out + 81] |= x;
      out += 2;
      ++in;
    }
    out += 80;
    in += 40;
  }
  return true;
}

}  // namespace afu
