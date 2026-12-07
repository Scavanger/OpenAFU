// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/host.h"

#include <cstdio>
#include <cstring>
#include <stdexcept>

namespace afu::space {

ArenaMem::ArenaMem() : table_(std::size_t(1) << 20, nullptr) {}

void ArenaMem::map(std::uint32_t address, std::uint32_t size) {
  for (std::uint64_t a = address & ~std::uint32_t(kPage - 1); a < std::uint64_t(address) + size; a += kPage) {
    std::uint8_t*& p = table_[std::size_t(a >> 12)];
    if (p) continue;
    pages_.push_back(std::make_unique<std::uint8_t[]>(kPage));
    std::memset(pages_.back().get(), 0, kPage);
    p = pages_.back().get();
  }
}

std::uint32_t ArenaMem::r32(std::uint32_t a) {
  if ((a & (kPage - 1)) <= kPage - 4) {
    std::uint32_t v;
    std::memcpy(&v, at(a, false), 4);
    return v;
  }
  return std::uint32_t(r8(a)) | std::uint32_t(r8(a + 1)) << 8 | std::uint32_t(r8(a + 2)) << 16 | std::uint32_t(r8(a + 3)) << 24;
}

void ArenaMem::w32(std::uint32_t a, std::uint32_t v) {
  if ((a & (kPage - 1)) <= kPage - 4) {
    std::memcpy(at(a, true), &v, 4);
    return;
  }
  for (int k = 0; k < 4; ++k) w8(a + std::uint32_t(k), std::uint8_t(v >> (8 * k)));
}

void ArenaMem::read(std::uint32_t a, void* out, std::size_t n) {
  auto* d = static_cast<std::uint8_t*>(out);
  while (n) {
    const std::size_t chunk = std::min<std::size_t>(n, kPage - (a & (kPage - 1)));
    std::memcpy(d, at(a, false), chunk);
    a += std::uint32_t(chunk);
    d += chunk;
    n -= chunk;
  }
}

void ArenaMem::write(std::uint32_t a, const void* in, std::size_t n) {
  auto* s = static_cast<const std::uint8_t*>(in);
  while (n) {
    const std::size_t chunk = std::min<std::size_t>(n, kPage - (a & (kPage - 1)));
    std::memcpy(at(a, true), s, chunk);
    a += std::uint32_t(chunk);
    s += chunk;
    n -= chunk;
  }
}

void ArenaMem::fill(std::uint32_t a, std::uint8_t v, std::size_t n) {
  while (n) {
    const std::size_t chunk = std::min<std::size_t>(n, kPage - (a & (kPage - 1)));
    std::memset(at(a, true), v, chunk);
    a += std::uint32_t(chunk);
    n -= chunk;
  }
}

std::string guest_format(Mem& m, std::uint32_t fmt, const std::uint32_t* args, std::size_t count) {
  std::string out;
  std::size_t next = 0;
  auto arg = [&]() -> std::uint32_t { return next < count ? args[next++] : 0; };
  auto str = [&](std::uint32_t p, int precision) {
    std::string s;
    if (p == 0) return std::string("(null)");
    for (std::uint32_t k = 0; precision < 0 || int(k) < precision; ++k) {
      const char c = char(m.r8(p + k));
      if (!c) break;
      s += c;
    }
    return s;
  };
  for (std::uint32_t p = fmt;; ++p) {
    char c = char(m.r8(p));
    if (!c) break;
    if (c != '%') {
      out += c;
      continue;
    }
    std::string spec = "%";
    c = char(m.r8(++p));
    while (c == '-' || c == '+' || c == ' ' || c == '#' || c == '0') {
      spec += c;
      c = char(m.r8(++p));
    }
    if (c == '*') {
      spec += std::to_string(std::int32_t(arg()));
      c = char(m.r8(++p));
    } else {
      while (c >= '0' && c <= '9') {
        spec += c;
        c = char(m.r8(++p));
      }
    }
    int precision = -1;
    if (c == '.') {
      spec += c;
      c = char(m.r8(++p));
      precision = 0;
      if (c == '*') {
        precision = std::int32_t(arg());
        spec += std::to_string(precision);
        c = char(m.r8(++p));
      } else {
        while (c >= '0' && c <= '9') {
          precision = precision * 10 + (c - '0');
          spec += c;
          c = char(m.r8(++p));
        }
      }
    }
    bool shortv = false;
    while (c == 'h' || c == 'l' || c == 'L' || c == 'N' || c == 'F') {
      if (c == 'h') shortv = true;
      c = char(m.r8(++p));
    }
    char buf[512];
    switch (c) {
      case 'd': case 'i': {
        std::int32_t v = std::int32_t(arg());
        if (shortv) v = std::int16_t(v);
        std::snprintf(buf, sizeof buf, (spec + "d").c_str(), v);
        out += buf;
        break;
      }
      case 'u': case 'x': case 'X': case 'o': {
        std::uint32_t v = arg();
        if (shortv) v &= 0xffff;
        std::snprintf(buf, sizeof buf, (spec + c).c_str(), v);
        out += buf;
        break;
      }
      case 'c':
        std::snprintf(buf, sizeof buf, (spec + "c").c_str(), int(char(arg())));
        out += buf;
        break;
      case 's': {
        const std::string s = str(arg(), precision);
        std::snprintf(buf, sizeof buf, (spec + "s").c_str(), s.c_str());
        out += buf;
        break;
      }
      case 'f': case 'e': case 'E': case 'g': case 'G': {
        const std::uint64_t lo = arg(), hi = arg();
        const std::uint64_t bits = lo | hi << 32;
        double d;
        std::memcpy(&d, &bits, 8);
        std::snprintf(buf, sizeof buf, (spec + c).c_str(), d);
        out += buf;
        break;
      }
      case 'p':
        std::snprintf(buf, sizeof buf, "%08X", arg());
        out += buf;
        break;
      case '%': out += '%'; break;
      case 0: return out;
      default: out += c; break;
    }
  }
  return out;
}

CombatHost::CombatHost(ArenaMem& m, CombatServices& services) : m_(m), services_(services) {}

std::uint32_t CombatHost::alloc(std::uint32_t size) {
  const std::uint32_t n = (size + 15) & ~15u;
  const std::uint32_t p = heap_ + 16;
  heap_ = p + n;
  if (heap_ > heap_end_) {
    m_.map(heap_end_, ((heap_ - heap_end_) + 0xffff) & ~0xffffu);
    heap_end_ += ((heap_ - heap_end_) + 0xffff) & ~0xffffu;
  }
  m_.w32(p - 4, size);
  m_.fill(p, 0, size);
  return p;
}

void CombatHost::free(std::uint32_t p) { (void)p; }

std::string CombatHost::text(std::uint32_t p) {
  std::string s;
  for (; p != 0; ++p) {
    const char c = char(m_.r8(p));
    if (!c) break;
    s += c;
  }
  return s;
}

std::uint32_t CombatHost::call(std::uint32_t a, std::initializer_list<std::uint32_t> list) {
  const std::vector<std::uint32_t> args(list);
  auto arg = [&](std::size_t i) { return i < args.size() ? args[i] : 0u; };
  switch (a) {
    // --- memory
    case 0x276ec: case 0x279a8: case 0x279e0: case 0x9a789: return alloc(arg(0));
    case 0x27714: free(arg(0)); return 1;
    case 0x9a7bf: case 0x279d0: case 0x21655: free(arg(0)); return 0;
    case 0x279a4: case 0x9a767: case 0x9a778: return 0;
    case 0x16894: return 0;
    case 0x42d80: return (arg(0) & 0xffff0000u) | m_.r16(arg(0) + 4);
    // --- C library
    case 0x12e60: return 0xffffffff;
    case 0x1422c: throw std::runtime_error("the original stopped: " + text(arg(1)));
    case 0x9a6a0: throw std::runtime_error("the 3D library stopped");
    case 0x27eac: services_.mono(guest_format(m_, arg(0), args.data() + 1, args.size() - 1)); return 0;
    case 0x9a744: services_.mono(text(arg(0))); return 0;
    case 0xb0b03: case 0x9a5b8: case 0x9a5dd: case 0x9a607: {
      const std::string s = guest_format(m_, arg(1), args.data() + 2, args.size() - 2);
      m_.write(arg(0), s.c_str(), s.size() + 1);
      return std::uint32_t(s.size());
    }
    case 0xb1b79: m_.w32(m_.g(0x1687f4), arg(0)); return 0;
    // --- the 3D library's file (one at a time)
    case 0x9a7ed: {
      auto bytes = services_.game_file(text(arg(0)));
      if (!bytes) return 0;
      file_ = std::move(*bytes);
      file_pos_ = 0;
      file_open_ = true;
      return 1;
    }
    case 0x9a9ce: {
      const std::size_t n = std::min<std::size_t>(arg(1), file_.size() - std::min(file_pos_, file_.size()));
      if (n) m_.write(arg(0), file_.data() + file_pos_, n);
      file_pos_ += n;
      return arg(1);
    }
    case 0x9a950: return file_pos_ < file_.size() ? file_[file_pos_++] : 0xffffffff;
    case 0x9aae3: {
      const std::int32_t off = std::int32_t(arg(0));
      if (arg(1) == 0) file_pos_ = std::size_t(off);
      else if (arg(1) == 1) file_pos_ = std::size_t(std::int64_t(file_pos_) + off);
      else file_pos_ = std::size_t(std::int64_t(file_.size()) + off);
      return 1;
    }
    case 0x9a8fb: file_.clear(); file_open_ = false; return 0;
    // --- resources
    case 0x2160c: {
      auto bytes = services_.game_file(text(arg(0)));
      if (!bytes) return 0;
      const std::uint32_t p = alloc(std::uint32_t(bytes->size()));
      m_.write(p, bytes->data(), bytes->size());
      if (arg(1)) m_.w32(arg(1), std::uint32_t(bytes->size()));
      return p;
    }
    case 0x21aa9: {
      const std::uint32_t rec = arg(0);
      if (arg(1) == 0) {
        m_.w16(rec + 4, 0);
        m_.w32(rec + 8, 0);
        m_.w32(rec + 0xc, 0);
      } else {
        const std::uint32_t p = call(0x2160c, {arg(1), 0});
        m_.w16(rec + 4, m_.r16(p));
        m_.w32(rec + 0xc, p + 2);
      }
      return rec;
    }
    case 0x21b24: free(m_.r32(arg(0) + 0xc) - 2); return arg(0);
    case 0x21b52: {
      const std::uint32_t t = m_.r32(arg(0) + 0xc);
      return t - 2 + m_.r32(t + 4 * std::uint32_t(std::int32_t(std::int16_t(arg(1)))));
    }
    // --- stdio (the options file)
    case 0xb0d1e: {
      auto bytes = services_.save_file(text(arg(0)));
      if (!bytes) return 0;
      streams_.push_back({std::move(*bytes), 0});
      return std::uint32_t(streams_.size());
    }
    case 0xb0dcd: {
      if (arg(3) == 0 || arg(3) > streams_.size()) return 0;
      Stream& s = streams_[arg(3) - 1];
      const std::size_t want = std::size_t(arg(1)) * arg(2);
      const std::size_t n = std::min(want, s.bytes.size() - std::min(s.pos, s.bytes.size()));
      if (n) m_.write(arg(0), s.bytes.data() + s.pos, n);
      s.pos += n;
      return arg(1) ? std::uint32_t(n / arg(1)) : 0;
    }
    case 0xb0f7e: return 0;
    // --- screen library
    case 0x35064:
      for (std::uint32_t k = 0; k < 4; ++k) m_.w16(m_.g(0x159518) + 2 * k, std::uint16_t(m_.r32(arg(0) + 4 * k)));
      return 0;
    case 0x28149: return 0;  // the monochrome debug screen cleared
    default:
      if (on_missing) on_missing(a, args);
      return 0;
  }
}

}  // namespace afu::space
