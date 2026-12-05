// SPDX-License-Identifier: GPL-3.0-or-later
// Native versions of functions of the original program (English 1.01a addresses), checked
// against the original by Shadow. Each one says which original routine it stands for and how it
// was understood (decompile + disassembly).
#include <cstdint>
#include <string>

#include "afu/dos/natives_script.h"
#include "afu/dos/shadow.h"

namespace afu::dos {

namespace {

// ---------------------------------------------------------------- Watcom C runtime

// rand (0xb1b57): the state lives at 0x1687f4 (0xb1b51 returns its guest address 0x81587f4).
uint64_t native_rand(NativeCall& c) {
  const uint32_t at = c.at(0x1687f4);
  const uint32_t state = c.mem.r32(at) * 0x41c64e6du + 0x3039u;
  c.mem.w32(at, state);
  return (state >> 16) & 0x7fff;
}

// toupper for ASCII letters only (0xb2de9), on an int.
int32_t upper(int32_t ch) { return ch >= 'a' && ch <= 'z' ? ch - 0x20 : ch; }

// stricmp (0xb2e10): ASCII letters compared as lower case; returns the difference of the first
// bytes that differ (as the original: low byte of the first minus low byte of the second).
int32_t stricmp_guest(Guest& m, uint32_t a, uint32_t b) {
  for (;;) {
    uint8_t x = m.r8(a), y = m.r8(b);
    if (x >= 'A' && x <= 'Z') x = uint8_t(x + 0x20);
    if (y >= 'A' && y <= 'Z') y = uint8_t(y + 0x20);
    if (x != y || y == 0) return int32_t(x) - int32_t(y);
    ++a;
    ++b;
  }
}

// ---------------------------------------------------------------- lib/util.cpp

// Random(n) (0x281dd): ((rand() & 0xff) * n + 0x80) >> 8. The original stops the game if that is
// larger than n (cannot happen for sensible n); left to the original.
uint64_t native_random(NativeCall& c) {
  const uint32_t n = c.arg(0);
  const uint32_t v = ((uint32_t(native_rand(c)) & 0xff) * n + 0x80) >> 8;
  if (v > n) throw NotHandled{"Random: result above n"};
  return v;
}

// ---------------------------------------------------------------- lib/dounzip.cpp

// The zip directory hash (0x15f48): sum of toupper(signed char) x position (from 1), low 24 bits,
// modulo 0x1000.
uint32_t zip_hash(Guest& m, uint32_t name) {
  int32_t sum = 0;
  for (int32_t i = 1;; ++i) {
    const int8_t ch = int8_t(m.r8(name + uint32_t(i - 1)));
    if (!ch) break;
    sum += upper(ch) * i;
  }
  return uint32_t((sum & 0xffffff) % 0x1000);
}

// ZipFind(table, name) (0x15f90): the bucket list at table + 4 x hash; entries start with their
// name, the next entry is at +0x1c. Returns the entry or 0.
uint64_t native_zip_find(NativeCall& c) {
  const uint32_t table = c.arg(0), name = c.arg(1);
  uint32_t link = table + 4 * zip_hash(c.mem, name);
  while (c.mem.r32(link) != 0) {
    const uint32_t entry = c.mem.r32(link);
    if (stricmp_guest(c.mem, entry, name) == 0) return entry;
    link = entry + 0x1c;
  }
  return 0;
}


// ---------------------------------------------------------------- 4-bit ADPCM decoders (lib/win.cpp area)
// Both decode the game's .vac/.mac/.rac sound data while it plays. Tables in the code segment:
// index changes (signed bytes) at 0x35a52, step sizes (89 shorts) at 0x35a62. Output is 16-bit
// samples when the state's word at +0xc is 0x10, else unsigned 8-bit ((sample + 0x8000) >> 8).

int32_t clamp16(int32_t v) { return v < -0x8000 ? -0x8000 : v > 0x7fff ? 0x7fff : v; }

// Decode(src, dst, n, state) for mono (0x35b38). State: +0 predictor (i32), +8 step (i16),
// +0xa step index (i16), +0xc output bits. n / 2 (rounded toward zero) samples are written, two
// per source byte, low nibble first.
uint64_t native_adpcm_mono(NativeCall& c) {
  uint32_t src = c.arg(0), dst = c.arg(1);
  const int32_t n = int32_t(c.arg(2));
  const uint32_t st = c.arg(3);
  Guest& m = c.mem;
  int16_t step_out = int16_t(m.r16(st + 8));
  int32_t step = step_out;
  int32_t pred = int32_t(m.r32(st));
  int16_t index = int16_t(m.r16(st + 0xa));
  const int32_t samples = n / 2;
  const bool wide = int16_t(m.r16(st + 0xc)) == 0x10;
  auto delta_index = [&](uint8_t nib) { return int16_t(int8_t(m.r8(c.at(0x35a52) + nib))); };
  auto step_at = [&](int16_t i) { return int16_t(m.r16(c.at(0x35a62) + 2 * uint32_t(i))); };
  auto put = [&](int32_t v, int which) {  // which: 0 first, 1 second sample of the byte
    if (wide) m.w16(dst + 2 * uint32_t(which), uint16_t(int16_t(v)));
    else m.w8(dst + uint32_t(which), uint8_t(uint32_t(v + 0x8000) >> 8));
  };
  for (int32_t k = 0; k < samples; k += 2) {
    const uint8_t b = m.r8(src);
    uint8_t nib = b & 0xf;
    int32_t d = int32_t((uint32_t(nib & 7) * 2 + 1) * uint32_t(step)) >> 3;
    if (b & 8) d = -d;
    pred = clamp16(pred + d);
    put(pred, 0);
    index = int16_t(index + delta_index(nib));
    if (index < 0) index = 0; else if (index > 0x58) index = 0x58;
    nib = b >> 4;
    ++src;
    d = int32_t((uint32_t(nib & 7) * 2 + 1) * uint32_t(int32_t(step_at(index)))) >> 3;
    if (nib & 8) d = -d;
    pred = clamp16(pred + d);
    put(pred, 1);
    dst += wide ? 4 : 2;
    index = int16_t(index + delta_index(nib));
    if (index < 0) index = 0; else if (index > 0x58) index = 0x58;
    step = step_at(index);
    step_out = step_at(index);
  }
  m.w16(st + 8, uint16_t(step_out));
  m.w32(st, uint32_t(pred));
  m.w16(st + 0xa, uint16_t(index));
  return 0;
}

// Decode(src, dst, n, state) for stereo (0x35e15): n >> 2 sample pairs. Each channel has its own
// stream state (left at +0, right at +0x10: predictor i32, held byte u16 at +4, step i16 at +8,
// index i16 at +0xa, toggle u16 at +0xe) and takes a new source byte every other sample.
uint64_t native_adpcm_stereo(NativeCall& c) {
  uint32_t src = c.arg(0), dst = c.arg(1);
  const uint32_t pairs = c.arg(2) >> 2;
  const uint32_t st = c.arg(3);
  Guest& m = c.mem;
  const bool wide = int16_t(m.r16(st + 0xc)) == 0x10;
  auto channel = [&](uint32_t s) -> int32_t {  // one sample of the channel whose state is at s
    const uint16_t toggle = m.r16(s + 0xe);
    m.w16(s + 0xe, uint16_t(toggle ^ 1));
    uint32_t nib;
    if (uint8_t(toggle) == 1) {
      nib = uint32_t(m.r16(s + 4) >> 4);
    } else {
      const uint8_t b = m.r8(src);
      m.w16(s + 4, b);
      nib = b & 0xf;
      ++src;
    }
    int32_t d = int32_t(((nib & 7) * 2 + 1) * uint32_t(int32_t(int16_t(m.r16(s + 8))))) >> 3;
    if (nib & 8) d = -d;
    const int32_t pred = clamp16(d + int32_t(m.r32(s)));
    m.w32(s, uint32_t(pred));
    int16_t index = int16_t(int16_t(int8_t(m.r8(c.at(0x35a52) + nib))) + int16_t(m.r16(s + 0xa)));
    if (index < 0) index = 0; else if (index > 0x58) index = 0x58;
    m.w16(s + 0xa, uint16_t(index));
    m.w16(s + 8, m.r16(c.at(0x35a62) + 2 * uint32_t(index)));
    return pred;
  };
  for (uint32_t k = 0; k < pairs; ++k) {
    const int32_t l = channel(st);
    if (wide) m.w16(dst, uint16_t(int16_t(l))); else m.w8(dst, uint8_t(uint32_t(l + 0x8000) >> 8));
    const int32_t r = channel(st + 0x10);
    if (wide) { m.w16(dst + 2, uint16_t(int16_t(r))); dst += 4; }
    else { m.w8(dst + 1, uint8_t(uint32_t(r + 0x8000) >> 8)); dst += 2; }
  }
  return 0;
}

struct Known {
  uint32_t address;
  const char* name;
  Signature sig;
  NativeFn fn;
};

const Known kNatives[] = {
    {0xb1b57, "rand", {0, Signature::Returns::Eax, false}, native_rand},
    {0x281dd, "Random", {1, Signature::Returns::Eax, false}, native_random},
    {0x15f90, "ZipFind", {2, Signature::Returns::Eax, false}, native_zip_find},
    {0x35b38, "AdpcmMono", {4, Signature::Returns::Nothing, false}, native_adpcm_mono},
    {0x35e15, "AdpcmStereo", {4, Signature::Returns::Nothing, false}, native_adpcm_stereo},
    {0xa5939, "EvaluateCondition", {2, Signature::Returns::Eax, false}, native_evaluate_condition},
    {0xa49bb, "ExecBeamDown", {2, Signature::Returns::Eax, false}, native_exec_beam_down},
    {0xa4a86, "ExecTrigger", {2, Signature::Returns::Eax, false}, native_exec_trigger},
    {0xa5047, "ExecPlanet", {2, Signature::Returns::Eax, false}, native_exec_planet},
    {0xa50a6, "ExecEncounter", {0, Signature::Returns::Eax, false}, native_exec_encounter},
};

}  // namespace

void add_natives(Shadow& shadow, const std::map<std::string, Shadow::Mode>& modes) {
  for (const Known& k : kNatives) {
    auto it = modes.find(k.name);
    if (it == modes.end()) it = modes.find("*");
    shadow.add(k.address, k.name, k.sig, k.fn, it == modes.end() ? Shadow::Mode::Off : it->second);
  }
}

}  // namespace afu::dos
