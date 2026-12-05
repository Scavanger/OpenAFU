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


// ---------------------------------------------------------------- screen copy (lib/win.cpp, hand-written asm)

// ScreenFlushDirtyRows (0x343ee): for each of [0x105344] rows with a dirty span (start
// 0x151380[row], end 0x152380[row]) copies that part of the back-buffer row (row pointers
// 0x150350) to the screen with the blit routine in [0x157422], then resets the span. Native here
// for the usual case: the blit is BlitRowBanked (0x34ce2) and every row lies in the video bank
// that is already selected. A bank switch (INT 10h 4F05), the mouse-pointer overlay
// (FlushRowUnderCursor 0x34512) or the pointer-busy path leaves the whole call to the original.
uint64_t native_screen_flush(NativeCall& c) {
  Guest& m = c.mem;
  if (m.r32(c.at(0x157422)) != c.at(0x34ce2)) throw NotHandled{"other blit routine"};
  m.w32(c.at(0x15839c), 0);
  m.w32(c.at(0x151358), 1);
  if (m.r32(c.at(0x15135c)) == 0) {
    const uint32_t rows = m.r32(c.at(0x105344));
    const bool cursor = m.r32(c.at(0x151354)) != 0;
    const int32_t cur_y = int32_t(m.r32(c.at(0x151368))), cur_h = int32_t(m.r32(c.at(0x151370)));
    const int32_t cur_x = int32_t(m.r32(c.at(0x151364))), cur_w = int32_t(m.r32(c.at(0x15136c)));
    const uint32_t bank = m.r32(c.at(0x157436));
    for (uint32_t row = 0; row < rows; ++row) {
      const int32_t lo = int32_t(m.r32(c.at(0x151380) + 4 * row)), hi = int32_t(m.r32(c.at(0x152380) + 4 * row));
      int32_t len = hi - lo;
      if (len <= 0) continue;  // (the pointer-busy flag 0x15839c is 0 here: set above)
      // The original takes the pointer path when the row is in the pointer's band and the span
      // reaches past the pointer's left edge.
      if (cursor && int32_t(row) >= cur_y && int32_t(row) < cur_y + cur_h && hi - cur_x > 0 &&
          !(lo > cur_x && lo - cur_x >= cur_w))
        throw NotHandled{"row under the mouse pointer"};
      uint32_t src = m.r32(c.at(0x150350) + 4 * row) + uint32_t(lo);
      uint32_t dst = m.r32(c.at(0x157484) + 4 * row) + uint32_t(lo);
      uint32_t want = m.r32(c.at(0x157c04) + 4 * row);
      uint32_t n = uint32_t(len);
      if (want & 0x8000) {  // the row crosses into the next bank
        want &= 0x7fff;
        if (dst >= 0xb0000) {  // this part lies wholly in the next bank
          dst -= 0x10000;
          want += m.r32(c.at(0x15743a));
        } else if (int32_t(dst + n - 0xb0000) > 0) {
          throw NotHandled{"bank switch"};  // the row is split: the second half needs the next bank
        }
      }
      if (want != bank) throw NotHandled{"bank switch"};
      for (uint32_t k = 0; k < (n >> 2); ++k) m.w32(dst + 4 * k, m.r32(src + 4 * k));  // rep movsd
      m.w32(c.at(0x151380) + 4 * row, 0xffff);
      m.w32(c.at(0x152380) + 4 * row, 0);
    }
  }
  m.w32(c.at(0x151358), 0);
  return 0;
}


// ---------------------------------------------------------------- window manager (lib/newwins.cpp)

// WindowManagerUpdate(int* result) (0x1b787): windows in the list at 0x18a644 (count 0x18a640;
// the root window 0x18aa44 has no parent). Window: +0 parent, +0x14 flags (dword), relative
// rectangle +0x18..+0x1e, absolute rectangle +0x20 x0, +0x22 y0, +0x24 x1, +0x26 y1 (i16),
// +0x34 save buffer (+0 size, +4 x, +6 y, +8 w, +0xa h, +0xc pixels). Recomputes the absolute
// rectangles, sorts the list when 0x18aa59 & 0x40, clears the redraw bits of windows hidden
// behind a covering window, refreshes save buffers, then asks each window that needs it to draw
// (event 8) and marks its rows for the screen copy. Called on every pass of the window loop
// (0x1be4d), hundreds of times a second on busy screens.
uint64_t native_window_manager(NativeCall& c) {
  Guest& m = c.mem;
  const uint32_t result = c.arg(0);
  const uint32_t list = c.at(0x18a644);
  auto count = [&] { return int32_t(m.r32(c.at(0x18a640))); };
  auto win = [&](int32_t i) { return m.r32(list + 4 * uint32_t(i)); };
  auto s16 = [&](uint32_t a) { return int32_t(int16_t(m.r16(a))); };
  // Two locals the original reads on one path without setting them (stack slots [ebp-8], [ebp-4]).
  int32_t old_x = int32_t(m.r32(c.esp - 24)), old_y = int32_t(m.r32(c.esp - 20));

  for (int32_t i = 0; i < count(); ++i) {
    const uint32_t w = win(i);
    if (w == c.at(0x18aa44)) continue;
    const uint32_t p = m.r32(w);
    m.w16(w + 0x20, uint16_t(m.r16(p + 0x20) + m.r16(w + 0x18)));
    m.w16(w + 0x22, uint16_t(m.r16(p + 0x22) + m.r16(w + 0x1a)));
    m.w16(w + 0x24, uint16_t(m.r16(p + 0x20) + m.r16(w + 0x1c)));
    m.w16(w + 0x26, uint16_t(m.r16(p + 0x22) + m.r16(w + 0x1e)));
  }
  if (m.r8(c.at(0x18aa59)) & 0x40) {
    c.call(0x1b5dd, {list, uint32_t(count()), 4, c.at(0x1b598)});  // sort, comparator 0x1b598
    m.w8(c.at(0x18aa59), m.r8(c.at(0x18aa59)) & 0xbf);
  }
  // w covers o: o's rectangle lies inside w's.
  auto covers = [&](uint32_t w, uint32_t o) {
    return s16(w + 0x20) <= s16(o + 0x20) && s16(o + 0x24) <= s16(w + 0x24) && s16(w + 0x22) <= s16(o + 0x22) &&
           s16(o + 0x26) <= s16(w + 0x26);
  };
  auto redraw = [&](uint32_t w) { c.call(0x1b2e2, {w, 10, w + 0x20, 0}); };
  uint32_t last = 0;  // the last covering window seen (kept across windows, as in the original)
  for (int32_t i = 0; i < count(); ++i) {
    const uint32_t w = win(i);
    if (m.r8(w + 0x15) & 2) continue;
    if (!(m.r8(w + 0x14) & 0x10)) {
      if (!(m.r8(w + 0x14) & 6)) continue;
      if (m.r8(w + 0x15) & 0x20) {
        for (int32_t k = i - 1;; --k) {
          last = w;
          if (k < 0) break;
          if (covers(w, win(k))) {
            const uint32_t mask = m.r32(w + 0x34) ? 0xe : 6;
            const uint32_t o = win(k);
            m.w32(o + 0x14, m.r32(o + 0x14) & ~mask);
          }
        }
      }
      if (last == 0) {
        redraw(w);
      } else if (s16(w + 0x20) < s16(last + 0x20) || s16(last + 0x24) < s16(w + 0x24) || s16(w + 0x22) < s16(last + 0x22) ||
                 s16(last + 0x26) < s16(w + 0x26)) {
        redraw(w);
      }
    } else {
      redraw(w);
      if (m.r8(w + 0x15) & 0x20) {
        for (int32_t k = i - 1;; --k) {
          last = w;
          if (k < 0) break;
          if (covers(w, win(k))) {
            const uint32_t o = win(k);
            m.w8(o + 0x14, m.r8(o + 0x14) & 0xf9);
          }
        }
      }
    }
  }
  for (int32_t i = 0; i < count(); ++i) {
    const uint32_t w = win(i);
    if ((m.r32(w + 0x14) & 0x108) == 0x108 && m.r32(w + 0x34)) c.call(0x1b6a1, {w, m.r32(w + 0x34) + 4});
  }
  for (int32_t i = 0; i < count(); ++i) {
    const uint32_t w = win(i);
    if ((m.r32(w + 0x14) & 0x310) != 0x110) continue;
    const int32_t width = s16(w + 0x24) - s16(w + 0x20) + 1, height = s16(w + 0x26) - s16(w + 0x22) + 1;
    if (width + height <= 2) continue;
    int32_t size = int32_t(uint32_t(width) * uint32_t(height) + 0xf);
    if (const uint32_t buf = m.r32(w + 0x34); buf != 0) {
      old_x = -1;
      old_y = -1;
      if (int32_t(m.r32(buf)) < size) {
        c.call(0x279d0, {buf});
        const uint32_t nb = c.call(0x279e0, {uint32_t(size), c.at(0xf1150), 0x2e5});
        m.w32(w + 0x34, nb);
        m.w16(m.r32(w + 0x34) + 8, 0);
      } else {
        old_x = s16(buf + 4);
        old_y = s16(buf + 6);
        size = int32_t(m.r32(buf));
      }
    } else {
      const uint32_t nb = c.call(0x279e0, {uint32_t(size), c.at(0xf1163), 0x2f1});
      m.w32(w + 0x34, nb);
      m.w16(m.r32(w + 0x34) + 8, 0);
    }
    uint32_t buf = m.r32(w + 0x34);
    m.w16(buf + 4, m.r16(w + 0x20));
    m.w16(buf + 6, m.r16(w + 0x22));
    m.w32(buf, uint32_t(size));
    if (s16(buf + 4) != old_x || s16(buf + 6) != old_y || s16(buf + 8) != width || s16(buf + 0xa) != height) {
      c.call(0x330b6, {uint32_t(s16(buf + 4)), uint32_t(s16(buf + 6)), uint32_t(int32_t(int16_t(width))),
                       uint32_t(int32_t(int16_t(height))), buf + 0xc, 0});
      buf = m.r32(w + 0x34);
      m.w16(buf + 8, uint16_t(width));
      m.w16(buf + 0xa, uint16_t(height));
    }
  }
  if (c.replacing) {
    // The draw requests run each window's own drawing code, which can take long, wait or loop:
    // the original does them, continuing at the start of its last loop (0x1bd0c) with its stack
    // frame as its prologue builds it (push ebx, esi, edi, ebp; mov ebp, esp; sub esp, 0x34).
    // The two locals it may read uninitialised on its next call get their final values.
    c.resume = [old_x, old_y, at = c.at(0x1bd0c)](machine::Cpu& cpu) {
      using machine::EBX; using machine::ESI; using machine::EDI; using machine::EBP; using machine::ESP;
      cpu.push32(cpu.r[EBX]);
      cpu.push32(cpu.r[ESI]);
      cpu.push32(cpu.r[EDI]);
      cpu.push32(cpu.r[EBP]);
      cpu.r[EBP] = cpu.r[ESP];
      cpu.r[ESP] -= 0x34;
      cpu.mem.write32(cpu.r[EBP] - 8, uint32_t(old_x));
      cpu.mem.write32(cpu.r[EBP] - 4, uint32_t(old_y));
      cpu.eip = at;
    };
    return 0;
  }
  for (int32_t i = 0; i < count(); ++i) {
    const uint32_t w = win(i);
    if ((m.r8(w + 0x14) & 6) && !(m.r8(w + 0x15) & 2) && s16(w + 0x20) < s16(w + 0x24) && s16(w + 0x22) < s16(w + 0x26)) {
      const int32_t r = int32_t(c.call(0x1aab0, {w, 8, 0, 0}));  // WindowDispatchEvent(w, draw)
      m.w32(result, uint32_t(r));
      if (r >= 0) return 0;
      if ((m.r8(w + 0x14) & 4) && r != -2)
        c.call(0x345ba, {uint32_t(s16(w + 0x20)), uint32_t(s16(w + 0x22)), uint32_t(s16(w + 0x24)), uint32_t(s16(w + 0x26))});
    }
    m.w8(w + 0x14, m.r8(w + 0x14) & 0xc1);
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
    {0x1b787, "WindowManager",
     {1, Signature::Returns::Nothing, false,
      {{0x1b5dd, 4}, {0x1b2e2, 4}, {0x1b6a1, 2}, {0x279d0, 1}, {0x279e0, 3}, {0x330b6, 6}, {0x1aab0, 4}, {0x345ba, 4}}},
     native_window_manager},
    {0x343ee, "ScreenFlush", {0, Signature::Returns::Nothing, false}, native_screen_flush},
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
