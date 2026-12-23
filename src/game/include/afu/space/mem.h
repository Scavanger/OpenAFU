// SPDX-License-Identifier: GPL-3.0-or-later
// The 3D renderer's memory, laid out as the original's. The renderer's globals, the model data and
// the polygon lists are woven together by pointers, so the ported code works on one address space
// with the original's layout: the program's own addresses (globals) are moved by `shift`, pointers
// stored in memory are used as they are.
#pragma once
#include <cstdint>
#include <cstring>
#include <unordered_map>

#include "afu/bitmaps.h"

namespace afu::space {

class Mem {
 public:
  virtual ~Mem() = default;
  virtual std::uint8_t r8(std::uint32_t a) = 0;
  virtual void w8(std::uint32_t a, std::uint8_t v) = 0;
  virtual std::uint16_t r16(std::uint32_t a) { return std::uint16_t(r8(a) | r8(a + 1) << 8); }
  virtual std::uint32_t r32(std::uint32_t a) { return std::uint32_t(r16(a)) | std::uint32_t(r16(a + 2)) << 16; }
  virtual void w32(std::uint32_t a, std::uint32_t v) {
    w8(a, std::uint8_t(v));
    w8(a + 1, std::uint8_t(v >> 8));
    w8(a + 2, std::uint8_t(v >> 16));
    w8(a + 3, std::uint8_t(v >> 24));
  }
  void w16(std::uint32_t a, std::uint16_t v) {
    w8(a, std::uint8_t(v));
    w8(a + 1, std::uint8_t(v >> 8));
  }
  float rf(std::uint32_t a) {
    const std::uint32_t v = r32(a);
    float f;
    std::memcpy(&f, &v, 4);
    return f;
  }
  void wf(std::uint32_t a, float f) {
    std::uint32_t v;
    std::memcpy(&v, &f, 4);
    w32(a, v);
  }
  double rd(std::uint32_t a) {
    const std::uint64_t v = std::uint64_t(r32(a)) | std::uint64_t(r32(a + 4)) << 32;
    double d;
    std::memcpy(&d, &v, 8);
    return d;
  }
  void rfv(std::uint32_t a, float* f, int n) {
    for (int k = 0; k < n; ++k) f[k] = rf(a + 4 * std::uint32_t(k));
  }
  // A value read again late in a routine that an interrupt may have changed meanwhile (the game
  // clock): the current value.
  virtual std::uint32_t live32(std::uint32_t a) { return r32(a); }
  // An uninitialised local the original reads (whatever its stack held): the bytes there here;
  // a memory without the original's stack history gives its own stand-in.
  virtual std::uint32_t stale32(std::uint32_t a) { return r32(a); }
  // A program address (a global of the original) in this memory.
  std::uint32_t g(std::uint32_t original) const { return original + shift; }
  // Localized literals can be longer than the space between two globals in 1.01a.
  std::uint32_t literal(std::uint32_t original) const {
    auto it = literals.find(original);
    return it == literals.end() ? g(original) : it->second;
  }
  std::unordered_map<std::uint32_t, std::uint32_t> literals;
  std::uint32_t shift = 0;
  // With a language pack: the fonts by their addresses, with accented letters, for translated text (gfx_text).
  std::unordered_map<std::uint32_t, Font> fonts;
};

}  // namespace afu::space
