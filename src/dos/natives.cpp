// SPDX-License-Identifier: GPL-3.0-or-later
// Native versions of functions of the original program (English 1.01a addresses), checked
// against the original by Shadow. Each one says which original routine it stands for and how it
// was understood (decompile + disassembly).
#include <algorithm>
#include <cstdint>
#include <functional>
#include <vector>
#include <string>

#include "afu/dos/natives_script.h"
#include "afu/space/tactics.h"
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
int32_t window_dispatch(NativeCall& c, uint32_t w, uint8_t ev, uint32_t data, uint32_t flags, int depth);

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
    // The last loop (draw requests) natively as far as it goes without the windows' own drawing
    // code: most passes only clear flags or dispatch to windows without a draw handler. When a
    // handler would run, or the background must be redrawn (0x345ba), the original continues
    // from that window, with its stack frame as its prologue builds it (push ebx, esi, edi, ebp;
    // mov ebp, esp; sub esp, 0x34) and the loop variables set: [ebp-0xc] = index, [ebp-0x14] =
    // window. The two locals it may read uninitialised on its next call get their final values.
    auto hand_over = [&](uint32_t at, int32_t i, uint32_t w) {
      c.resume = [old_x, old_y, at = c.at(at), i, w](machine::Cpu& cpu) {
        using machine::EBX; using machine::ESI; using machine::EDI; using machine::EBP; using machine::ESP;
        cpu.push32(cpu.r[EBX]);
        cpu.push32(cpu.r[ESI]);
        cpu.push32(cpu.r[EDI]);
        cpu.push32(cpu.r[EBP]);
        cpu.r[EBP] = cpu.r[ESP];
        cpu.r[ESP] -= 0x34;
        cpu.mem.write32(cpu.r[EBP] - 8, uint32_t(old_x));
        cpu.mem.write32(cpu.r[EBP] - 4, uint32_t(old_y));
        cpu.mem.write32(cpu.r[EBP] - 0xc, uint32_t(i));
        cpu.mem.write32(cpu.r[EBP] - 0x14, w);
        cpu.eip = at;
      };
      return 0;
    };
    for (int32_t i = 0; i < count(); ++i) {
      const uint32_t w = win(i);
      if ((m.r8(w + 0x14) & 6) && !(m.r8(w + 0x15) & 2) && s16(w + 0x20) < s16(w + 0x24) && s16(w + 0x22) < s16(w + 0x26)) {
        int32_t r = 0;
        try {
          r = window_dispatch(c, w, 8, 0, 0, 0);  // WindowDispatchEvent(w, draw)
        } catch (const NotHandled&) {
          return hand_over(0x1bd27, i, w);  // the original dispatches to this window itself
        }
        m.w32(result, uint32_t(r));
        if (r >= 0) break;
        if ((m.r8(w + 0x14) & 4) && r != -2) return hand_over(0x1bda7, i, w);  // background redraw
      }
      m.w8(w + 0x14, m.r8(w + 0x14) & 0xc1);
    }
    m.w32(c.esp - 24, uint32_t(old_x));
    m.w32(c.esp - 20, uint32_t(old_y));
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


// ---------------------------------------------------------------- Watcom C runtime (cdecl)

uint64_t native_strlen(NativeCall& c) {  // 0xb14e0
  uint32_t s = c.arg(0), n = 0;
  while (c.mem.r8(s + n)) ++n;
  return n;
}

uint64_t native_strcpy(NativeCall& c) {  // 0xb14f9: copies up to and including the 0; returns dst
  const uint32_t dst = c.arg(0), src = c.arg(1);
  for (uint32_t k = 0;; ++k) {
    const uint8_t b = c.mem.r8(src + k);
    c.mem.w8(dst + k, b);
    if (!b) break;
  }
  return dst;
}

uint64_t native_strcat(NativeCall& c) {  // 0xb151e: returns dst
  const uint32_t dst = c.arg(0), src = c.arg(1);
  uint32_t end = dst;
  while (c.mem.r8(end)) ++end;
  for (uint32_t k = 0;; ++k) {
    const uint8_t b = c.mem.r8(src + k);
    c.mem.w8(end + k, b);
    if (!b) break;
  }
  return dst;
}

// 0xb2860: 0 when equal, else -1 or 1 by the first differing byte (unsigned).
uint64_t native_strcmp(NativeCall& c) {
  const uint32_t a = c.arg(0), b = c.arg(1);
  if (a == b) return 0;
  for (uint32_t k = 0;; ++k) {
    const uint8_t x = c.mem.r8(a + k), y = c.mem.r8(b + k);
    if (x != y) return x < y ? 0xffffffffu : 1u;
    if (!x) return 0;
  }
}

// 0xb2829: dwords forward, then the remaining bytes (as rep movsd / rep movsb); returns dst.
uint64_t native_memcpy(NativeCall& c) {
  const uint32_t dst = c.arg(0), src = c.arg(1), n = c.arg(2);
  uint32_t k = 0;
  for (; k + 4 <= (n & ~3u); k += 4) c.mem.w32(dst + k, c.mem.r32(src + k));
  for (; k < n; ++k) c.mem.w8(dst + k, c.mem.r8(src + k));
  return dst;
}

// 0xb1560 (memset): every byte becomes the low byte of the value; returns dst.
uint64_t native_memset(NativeCall& c) {
  const uint32_t dst = c.arg(0), n = c.arg(2);
  const uint8_t v = uint8_t(c.arg(1));
  for (uint32_t k = 0; k < n; ++k) c.mem.w8(dst + k, v);
  return dst;
}

// 0xb0b03 sprintf(buf, fmt, ...): integer, character and string conversions with flags, width,
// precision and the h/l length letters. Floating-point and anything unusual are left to the
// original. Returns the number of characters written (without the 0).
uint64_t native_sprintf(NativeCall& c) {
  Guest& m = c.mem;
  const uint32_t buf = c.arg(0);
  uint32_t fmt = c.arg(1);
  int next = 2;
  std::string out;
  for (;;) {
    char ch = char(m.r8(fmt++));
    if (!ch) break;
    if (ch != '%') { out += ch; continue; }
    bool left = false, zero = false, plus = false, space = false, alt = false;
    for (;; ++fmt) {
      const char f = char(m.r8(fmt));
      if (f == '-') left = true;
      else if (f == '0') zero = true;
      else if (f == '+') plus = true;
      else if (f == ' ') space = true;
      else if (f == '#') alt = true;
      else break;
    }
    int width = 0, prec = -1;
    if (char(m.r8(fmt)) == '*') {
      width = int32_t(c.arg(next++));
      ++fmt;
      if (width < 0) { left = true; width = -width; }
    } else {
      while (char(m.r8(fmt)) >= '0' && char(m.r8(fmt)) <= '9') width = width * 10 + (char(m.r8(fmt++)) - '0');
    }
    if (char(m.r8(fmt)) == '.') {
      ++fmt;
      prec = 0;
      if (char(m.r8(fmt)) == '*') { prec = int32_t(c.arg(next++)); ++fmt; if (prec < 0) prec = -1; }
      else while (char(m.r8(fmt)) >= '0' && char(m.r8(fmt)) <= '9') prec = prec * 10 + (char(m.r8(fmt++)) - '0');
    }
    char len = 0;
    if (const char l = char(m.r8(fmt)); l == 'h' || l == 'l') { len = l; ++fmt; }
    if (char(m.r8(fmt)) == 'h' || char(m.r8(fmt)) == 'l' || char(m.r8(fmt)) == 'L' || char(m.r8(fmt)) == 'N' || char(m.r8(fmt)) == 'F')
      throw NotHandled{"sprintf: unusual length letter"};
    const char conv = char(m.r8(fmt++));
    std::string body, sign, prefix;
    switch (conv) {
      case '%': out += '%'; continue;
      case 'c': body = std::string(1, char(c.arg(next++))); prec = -1; zero = false; break;
      case 's': {
        const uint32_t p = c.arg(next++);
        if (!p) throw NotHandled{"sprintf: null string"};
        for (uint32_t k = 0; prec < 0 || int(k) < prec; ++k) {
          const char b = char(m.r8(p + k));
          if (!b) break;
          body += b;
        }
        prec = -1;
        zero = false;
        break;
      }
      case 'd': case 'i': case 'u': case 'x': case 'X': case 'o': {
        uint32_t raw = c.arg(next++);
        if (len == 'h') raw = conv == 'd' || conv == 'i' ? uint32_t(int32_t(int16_t(raw))) : raw & 0xffff;
        uint32_t mag = raw;
        if (conv == 'd' || conv == 'i') {
          if (int32_t(raw) < 0) { sign = "-"; mag = 0u - raw; }
          else if (plus) sign = "+";
          else if (space) sign = " ";
        }
        const unsigned base = conv == 'o' ? 8 : (conv == 'x' || conv == 'X') ? 16 : 10;
        const char* digits = conv == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";
        while (mag) { body.insert(body.begin(), digits[mag % base]); mag /= base; }
        if (prec < 0 && body.empty()) body = "0";
        while (prec >= 0 && int(body.size()) < prec) body.insert(body.begin(), '0');
        if (alt && raw) {
          if (base == 16) prefix = conv == 'X' ? "0X" : "0x";
          else if (base == 8 && body[0] != '0') body.insert(body.begin(), '0');
        }
        if (prec >= 0) zero = false;
        break;
      }
      default:
        throw NotHandled{std::string("sprintf: %") + conv};
    }
    const int used = int(sign.size() + prefix.size() + body.size());
    const int pad = width > used ? width - used : 0;
    if (left) out += sign + prefix + body + std::string(size_t(pad), ' ');
    else if (zero) out += sign + prefix + std::string(size_t(pad), '0') + body;
    else out += std::string(size_t(pad), ' ') + sign + prefix + body;
  }
  for (size_t k = 0; k < out.size(); ++k) m.w8(buf + uint32_t(k), uint8_t(out[k]));
  m.w8(buf + uint32_t(out.size()), 0);
  return out.size();
}


// WindowDispatchEvent(win, event, data, flags) (0x1aab0): offers an event to a window's handler
// table (+0x28 count, +0x2c mask of events it has, +0x30 entries of 0x14 bytes: +0 event,
// +0x10 handler) and then up the window tree (+0xc parent with flags 3 when flags & 2, +8 next
// with flags 3 when flags & 1). Events 6/7 toggle the window's pointer-inside bit (+0x14 bit 0).
// On busy screens almost every call only walks the tree: those are native. When a handler would
// run, the original does the whole call (handlers are arbitrary game code).
int32_t window_dispatch(NativeCall& c, uint32_t w, uint8_t ev, uint32_t data, uint32_t flags, int depth) {
  Guest& m = c.mem;
  if (depth > 64) throw NotHandled{"window tree too deep"};
  auto s16 = [&](uint32_t a) { return int32_t(int16_t(m.r16(a))); };
  int32_t r = -1;
  if (w != c.at(0x18aa44)) {
    const uint32_t p = m.r32(w);
    m.w16(w + 0x20, uint16_t(m.r16(p + 0x20) + m.r16(w + 0x18)));
    m.w16(w + 0x22, uint16_t(m.r16(p + 0x22) + m.r16(w + 0x1a)));
    m.w16(w + 0x24, uint16_t(m.r16(p + 0x20) + m.r16(w + 0x1c)));
    m.w16(w + 0x26, uint16_t(m.r16(p + 0x22) + m.r16(w + 0x1e)));
  }
  if (!(m.r8(w + 0x15) & 0x10) || ev == 8) {
    if (m.r32(w + 0x28) != 0) {
      bool outside = false;
      if (ev != 8 && ev != 9 && ev != 5 && ev != 10) {
        const int32_t x = int32_t(m.r32(data + 0xc)), y = int32_t(m.r32(data + 0x10));
        outside = x < s16(w + 0x20) || s16(w + 0x24) < x || y < s16(w + 0x22) || s16(w + 0x26) < y;
      }
      if (m.r32(w + 0x2c) & (1u << (ev & 0x1f))) {
        for (int32_t k = 0; k < int32_t(m.r32(w + 0x28)); ++k) {
          const uint32_t e = m.r32(w + 0x30) + uint32_t(k) * 0x14;
          if (m.r8(e) != ev) continue;
          switch (ev) {
            case 5: case 8: case 9: case 10:
              if (m.r32(e + 0x10)) throw NotHandled{"handler"};
              break;
            case 6:
              if (!outside && !(m.r8(w + 0x14) & 1)) {
                m.w8(w + 0x14, m.r8(w + 0x14) | 1);
                if (m.r32(e + 0x10)) throw NotHandled{"handler"};
              }
              break;
            case 7:
              if (outside && (m.r8(w + 0x14) & 1)) {
                m.w8(w + 0x14, m.r8(w + 0x14) & 0xfe);
                if (m.r32(e + 0x10)) throw NotHandled{"handler"};
              }
              break;
            default:
              if (!outside && m.r32(e + 0x10)) throw NotHandled{"handler"};
          }
        }
      }
    }
    if (!(m.r8(w + 0x15) & 0x10)) {
      if ((m.r8(w + 0x15) & 8) && (ev < 8 || ev > 9)) flags = 2;
      if (r == -1 && (flags & 2) && m.r32(w + 0xc)) {
        r = window_dispatch(c, m.r32(w + 0xc), ev, data, 3, depth + 1);
        if (r >= 0) return r;
      }
    }
  }
  if (r == -1 && (flags & 1) && m.r32(w + 8)) {
    const int32_t r2 = window_dispatch(c, m.r32(w + 8), ev, data, 3, depth + 1);
    if (r2 >= 0) return r2;
    r = r2;
  }
  if (flags == 0) r = -2;  // (no handler ran here: those calls are left to the original)
  return r;
}

uint64_t native_window_dispatch(NativeCall& c) {
  return uint32_t(window_dispatch(c, c.arg(0), uint8_t(c.arg(1)), c.arg(2), c.arg(3), 0));
}

// A stretch of a function compared like a call (from its address to one of `exits`, the stack
// pointer then entry + delta).
Signature range_signature(std::vector<Signature::Callee> callees, std::vector<uint32_t> exits, int32_t delta) {
  Signature s{0, Signature::Returns::Nothing, false, std::move(callees)};
  s.loop = true;
  s.loop_exits = std::move(exits);
  s.loop_exit_esp_delta = delta;
  return s;
}

// The main loop's pass (0x82915 → itself, or 0x82c57 when leaving).
std::vector<Signature::Callee> button_handlers(const std::function<uint32_t(uint32_t)>& r32, uint32_t list);
std::vector<Signature::Callee> tactic_handlers(const std::function<uint32_t(uint32_t)>& r32, uint32_t);
Signature space_frame_signature() {
  Signature s{0, Signature::Returns::Nothing, false, {{0x2769f, 0}, {0x33bda, 3}, {0x30846, 1}, {0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}};
  s.loop = true;
  s.loop_exits = {0x82c57};
  // SpaceInput's button handlers: its list is the loop's local at ebp - 0x14 (esp + 0x1c).
  // and the tactics interpreter's handlers (the ships' turns).
  s.dynamic_callees = [](const std::function<uint32_t(uint32_t)>& r32, uint32_t esp) {
    auto out = button_handlers(r32, r32(esp + 0x1c));
    auto more = tactic_handlers(r32, esp);
    out.insert(out.end(), more.begin(), more.end());
    return out;
  };
  return s;
}

// SpaceInput's button handlers (function pointers in its list) for this call.
std::vector<Signature::Callee> button_handlers(const std::function<uint32_t(uint32_t)>& r32, uint32_t list) {
  std::vector<Signature::Callee> out;
  const uint32_t n = r32(list), buttons = r32(list + 4);
  // Each pointer with the return address of 82e27's call through it.
  static const std::pair<uint32_t, uint32_t> sites[] = {{0x34, 0x82f57}, {0x38, 0x82fd3}, {0x3c, 0x83000}, {0x40, 0x83018}, {0x4c, 0x82f41}};
  for (uint32_t i = 0; i < n && i < 256; ++i)
    for (const auto& [o, site] : sites) {
      const uint32_t p = r32(buttons + i * 0x54 + o);
      if (p > DosMachine::kProgramShift) out.push_back({p - DosMachine::kProgramShift, 1, site});
    }
  return out;
}
std::vector<Signature::Callee> space_input_handlers(const std::function<uint32_t(uint32_t)>& r32, uint32_t esp) {
  return button_handlers(r32, r32(esp + 4));
}

// ListFreeAll's callback (its second argument), called from 0x2b636 / 0x2b66e.
std::vector<Signature::Callee> list_free_callback(const std::function<uint32_t(uint32_t)>& r32, uint32_t esp) {
  const uint32_t fn = r32(esp + 8);
  if (fn <= DosMachine::kProgramShift) return {};
  return {{fn - DosMachine::kProgramShift, 1, 0x2b636}, {fn - DosMachine::kProgramShift, 1, 0x2b66e}};
}

// The tactics interpreter's condition (0x1662bc, 0x33) and command (0x166374, 0x2e) handlers.
std::vector<Signature::Callee> tactic_handlers(const std::function<uint32_t(uint32_t)>& r32, uint32_t) {
  std::vector<Signature::Callee> out;
  auto table = [&](uint32_t at, uint32_t n) {
    for (uint32_t i = 0; i < n; ++i) {
      const uint32_t p = r32(at + DosMachine::kProgramShift + 4 * i);
      if (p <= DosMachine::kProgramShift || p == 0xffffffffu) continue;
      const uint32_t fn = p - DosMachine::kProgramShift;
      // the commands the interpreter runs itself (never through the table): 7e5d1, 7e719, 7e28e,
      // 7e409, 7e66a, 7e443, 7e837
      static const uint32_t kOwn[] = {0x7e5d1, 0x7e719, 0x7e28e, 0x7e409, 0x7e66a, 0x7e443, 0x7e837};
      if (std::find(std::begin(kOwn), std::end(kOwn), fn) != std::end(kOwn)) continue;
      // and the handlers done natively
      if (std::find(std::begin(space::kTacticNative), std::end(space::kTacticNative), fn) != std::end(space::kTacticNative)) continue;
      out.push_back({fn, 1, 0});
    }
  };
  table(0x1662bc, 0x33);
  table(0x166374, 0x2e);
  return out;
}

struct Known {
  uint32_t address;
  const char* name;
  Signature sig;
  NativeFn fn;
  // Natives this one runs itself: their not-native-yet callees are this one's too.
  std::vector<const char*> runs = {};
};

const Known kNatives[] = {
    {0xb1b57, "rand", {0, Signature::Returns::Eax, false}, native_rand},
    {0x281dd, "Random", {1, Signature::Returns::Eax, false}, native_random},
    {0xb14e0, "strlen", {1, Signature::Returns::Eax, false}, native_strlen},
    {0xb14f9, "strcpy", {2, Signature::Returns::Eax, false}, native_strcpy},
    {0xb151e, "strcat", {2, Signature::Returns::Eax, false}, native_strcat},
    {0xb2860, "strcmp", {2, Signature::Returns::Eax, false}, native_strcmp},
    {0xb2829, "memcpy", {3, Signature::Returns::Eax, false}, native_memcpy},
    {0xb1560, "memset", {3, Signature::Returns::Eax, false}, native_memset},
    {0xb0b03, "sprintf", {2, Signature::Returns::Eax, false}, native_sprintf},
    {0x15f90, "ZipFind", {2, Signature::Returns::Eax, false}, native_zip_find},
    {0x1aab0, "WindowDispatch", {4, Signature::Returns::Eax, false}, native_window_dispatch},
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
    {0xa4cd4, "ExecConversation", {2, Signature::Returns::Eax, false, {{0x9cd76, 5}}}, native_exec_conversation},
    {0xa4b4f, "ExecCommunicate", {2, Signature::Returns::Eax, false, {{0x659b0, 0}}}, native_exec_communicate},
    {0x25029, "SpriteStep",
     {1, Signature::Returns::Nothing, false,
      {{0x221b8, 1}, {0x239d8, 3}, {0x2232c, 1}, {0x22708, 5}, {0x22474, 1}, {0x22350, 2}, {0x225b8, 1}, {0x14874, 4}, {0x1b2e2, 4}}},
     native_sprite_step},
    {0xa45f0, "ExecPath", {2, Signature::Returns::Eax, false, {{0x3ff40, 1}, {0x3ff6e, 1}, {0x24b72, 4}}}, native_exec_path},
    {0xa50a6, "ExecEncounter", {0, Signature::Returns::Eax, false}, native_exec_encounter},
    {0xc87b8, "ProjectVertex", {1, Signature::Returns::Nothing, false}, native_project_vertex},
    {0xb8004, "SinCos", {3, Signature::Returns::Nothing, false}, native_sin_cos},
    {0xb81ec, "Distance", {2, Signature::Returns::Eax, false}, native_distance},
    {0xb82c0, "RotationMatrix", {4, Signature::Returns::Nothing, false}, native_rotation_matrix},
    {0xb83b8, "InverseRotationMatrix", {4, Signature::Returns::Nothing, false}, native_inverse_rotation_matrix},
    {0xb84b8, "Transform", {3, Signature::Returns::Nothing, false}, native_transform},
    {0xb8510, "Multiply", {3, Signature::Returns::Nothing, false}, native_multiply},
    {0xc86c0, "BoxInView", {2, Signature::Returns::Eax, false}, native_box_in_view},
    {0xbb74c, "TransformVertices", {1, Signature::Returns::Nothing, false}, native_transform_vertices},
    {0xbb938, "FaceVisibility", {1, Signature::Returns::Nothing, false}, native_face_visibility},
    {0xb8228, "Length", {1, Signature::Returns::Eax, false}, native_length},
    {0xb8250, "Normalize", {2, Signature::Returns::Nothing, false}, native_normalize},
    {0xbdbd0, "LightLevel", {1, Signature::Returns::Eax, false}, native_light_level},
    {0xbbbe8, "EmitPolygons",
     {1, Signature::Returns::Nothing, false,
      {{0xbdac4, 2}, {0xc0154, 2}, {0xc8fb8, 2}, {0xb9bb0, 2}, {0xbceb8, 5}, {0xbcd70, 5}}},
     native_emit_polygons},
    {0xbb6c8, "TransformAllVertices", {1, Signature::Returns::Nothing, false}, native_transform_all_vertices},
    {0xbd9d4, "LightsForObject", {1, Signature::Returns::Nothing, false}, native_lights_for_object},
    {0xbb7ec, "RenderSubmeshes",
     {2, Signature::Returns::Nothing, false,
      {{0xc7d84, 2}, {0xbdac4, 2}, {0xc0154, 2}, {0xc8fb8, 2}, {0xb9bb0, 2}, {0xbceb8, 5}, {0xbcd70, 5}}},
     native_render_submeshes},
    {0xbb504, "RenderObject",
     {1, Signature::Returns::Nothing, false,
      {{0xc7d84, 2}, {0xbdac4, 2}, {0xc0154, 2}, {0xc8fb8, 2}, {0xb9bb0, 2}, {0xbceb8, 5}, {0xbcd70, 5}}},
     native_render_object},
    {0xbdac4, "ShadeColour", {2, Signature::Returns::Eax, false}, native_shade_colour},
    {0xc0154, "FogColour", {2, Signature::Returns::Eax, false}, native_fog_colour},
    {0xb9bb0, "GrowScreenBox", {2, Signature::Returns::Nothing, false}, native_grow_screen_box},
    {0xc8fb8, "ClipPolygon", {2, Signature::Returns::Eax, false}, native_clip_polygon},
    {0xbcd70, "DrawPolygon", {5, Signature::Returns::Nothing, false, {{0xbde24, 1}}}, native_draw_polygon},
    {0xbceb8, "DrawPolygon2", {5, Signature::Returns::Nothing, false}, native_draw_polygon_2},
    {0xbcd34, "BeginFrame", {0, Signature::Returns::Nothing, false}, native_begin_frame},
    {0xc7d84, "SubmeshProgram", {2, Signature::Returns::Nothing, false}, native_submesh_program},
    {0xbe0ac, "FillTriangleNoDepth", {1, Signature::Returns::Nothing, false}, native_fill_triangle_no_depth},
    {0xbde24, "FillTriangle", {1, Signature::Returns::Nothing, false}, native_fill_triangle},
    {0xbb504, "ObjectChain", {1, Signature::Returns::Nothing, false},
     native_render_object_chain},
    {0x8f7cc, "UpdateCamera", {0, Signature::Returns::Nothing, false}, native_update_camera, {"RequestCamera", "PickCameraRequest", "ShipAtCamera", "FreeCamera", "CameraAboveShips"}},
    {0x8f692, "PickCameraRequest", {0, Signature::Returns::Nothing, false}, native_pick_camera_request},
    {0x8f3d6, "RequestCamera", {2, Signature::Returns::Nothing, false}, native_request_camera},
    {0x8fa44, "ShipAtCamera", {0, Signature::Returns::Eax, false}, native_ship_at_camera},
    {0x8fc4d, "FreeCamera", {0, Signature::Returns::Nothing, false}, native_free_camera},
    {0x90c97, "CameraBehind", {3, Signature::Returns::Nothing, false}, native_camera_behind},
    {0x8fef1, "CameraChase", {0, Signature::Returns::Al, false}, native_camera_chase},
    {0x90c4b, "CameraTurnedBehind", {0, Signature::Returns::Al, false}, native_camera_turned_behind},
    {0x9031e, "CameraSavedView", {0, Signature::Returns::Al, false}, native_camera_saved_view},
    {0x906a2, "CameraTopView", {0, Signature::Returns::Al, false}, native_camera_top_view},
    {0x8f924, "CycleCamera", {0, Signature::Returns::Nothing, false}, native_cycle_camera},
    {0x8fb92, "TurnCamera", {1, Signature::Returns::Nothing, false}, native_turn_camera},
    {0x826ff, "RedrawPanels", {0, Signature::Returns::Nothing, false}, native_redraw_panels},
    {0x97f95, "KeyBinding", {1, Signature::Returns::Eax, false}, native_key_binding},
    {0x7c554, "StartEvasion", {1, Signature::Returns::Nothing, false, {{0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_start_evasion},
    {0x8a5df, "SensorZoomIn", {0, Signature::Returns::Nothing, false}, native_sensor_zoom_in},
    {0x8a7d2, "SensorZoomOut", {0, Signature::Returns::Nothing, false}, native_sensor_zoom_out},
    {0x7cb69, "CloakStep", {2, Signature::Returns::Nothing, false}, native_cloak_step},
    {0x33d12, "GfxSetColours", {2, Signature::Returns::Nothing, false}, native_gfx_set_colours},
    {0x33d84, "GfxSaveState", {0, Signature::Returns::Nothing, false}, native_gfx_save_state},
    {0x33db1, "GfxRestoreState", {0, Signature::Returns::Nothing, false}, native_gfx_restore_state},
    {0x33dde, "GfxSetTarget", {1, Signature::Returns::Nothing, false}, native_gfx_set_target},
    {0x33e04, "GfxText", {3, Signature::Returns::Nothing, false}, native_gfx_text},
    {0x329bc, "DrawSprite", {3, Signature::Returns::Nothing, false}, native_draw_sprite},
    {0x315c7, "ButtonPicture", {1, Signature::Returns::Nothing, false}, native_button_picture},
    {0x318a5, "DrawLabel", {1, Signature::Returns::Nothing, false}, native_draw_label},
    {0x3191d, "DrawLabelPlain", {1, Signature::Returns::Nothing, false}, native_draw_label_plain},
    {0x317c4, "DrawFrame", {1, Signature::Returns::Nothing, false}, native_draw_frame},
    {0x313bc, "DrawSwitchPicture", {1, Signature::Returns::Nothing, false}, native_draw_switch_picture},
    {0x3136a, "DrawStill", {1, Signature::Returns::Nothing, false}, native_draw_still},
    {0x3174f, "DrawSliderPictures", {1, Signature::Returns::Nothing, false}, native_draw_slider_pictures},
    {0x314cc, "DrawLight", {1, Signature::Returns::Nothing, false}, native_draw_light},
    {0x3143f, "DrawPairPictures", {1, Signature::Returns::Nothing, false}, native_draw_pair_pictures},
    {0x32073, "DrawClearedBox", {1, Signature::Returns::Nothing, false}, native_draw_cleared_box},
    {0x31649, "DrawCaptionButton", {1, Signature::Returns::Nothing, false}, native_draw_caption_button},
    {0x3228c, "DrawGauge", {1, Signature::Returns::Nothing, false}, native_draw_gauge},
    {0x328f5, "DrawTextBox", {3, Signature::Returns::Nothing, false}, native_draw_text_box},
    {0x36113, "PutPicture", {3, Signature::Returns::Nothing, false}, native_put_picture},
    {0x31144, "DrawItems", {1, Signature::Returns::Nothing, false, {{0x27eac, 3}}}, native_draw_items},
    {0x28c01, "ButtonReady", {1, Signature::Returns::Al, false}, native_button_ready},
    {0x292cc, "SliderReady", {1, Signature::Returns::Al, false}, native_slider_ready},
    {0x28d24, "ButtonBlink", {1, Signature::Returns::Nothing, false}, native_button_blink},
    {0x28956, "BoxTimer", {1, Signature::Returns::Nothing, false}, native_box_timer},
    {0x2900e, "ToggleButton", {1, Signature::Returns::Nothing, false, {}}, native_toggle_button, {"MenuOpenGroup", "MenuCloseGroup"}},
    {0x2abf8, "RefreshGroup", {1, Signature::Returns::Nothing, false, {{0x225b8, 1}, {0x22350, 2}, {0x27eac, 4}}}, native_refresh_group, {"MenuOpenGroup", "MenuCloseGroup"}},
    {0x285a7, "NextKey", {1, Signature::Returns::Eax, false}, native_next_key},
    {0x2b000, "ListNodeAlloc", {0, Signature::Returns::Eax, false, {{0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}, {0x12e60, 0}, {0x1422c, 3}}}, native_list_node_alloc},
    {0x2b1e3, "ListNodeFree", {1, Signature::Returns::Nothing, false, {{0x27eac, 4}}}, native_list_node_free},
    {0x2b4c5, "ListPushFront", {2, Signature::Returns::Eax, false, {{0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}, {0x12e60, 0}, {0x1422c, 3}}}, native_list_push_front},
    {0x2b5fd, "ListFreeAll", {2, Signature::Returns::Nothing, false, {{0x27eac, 4}}, list_free_callback}, native_list_free_all},
    {0x2b76f, "ListRemove", {2, Signature::Returns::Eax, false, {{0x27eac, 4}}}, native_list_remove},
    {0xba4a4, "LoadModel", {1, Signature::Returns::Eax, false, {{0x9a7ed, 2}, {0x9a9ce, 2}, {0x9a789, 1}, {0x9aae3, 2}, {0x9a8fb, 0}, {0x9a767, 0}, {0x9a5b8, 3}, {0x9a5dd, 3}, {0x9a607, 3}, {0x9a744, 1}, {0x9a660, 0}, {0x9a778, 0}, {0x9a6a0, 0}}}, native_load_model, {"SubmeshProgram"}},
    {0xba96c, "ReleaseModel", {1, Signature::Returns::Nothing, false, {{0x9a7bf, 1}}}, native_release_model},
    {0x95298, "CreateEntity", {1, Signature::Returns::Eax, false, {{0x27eac, 3}, {0x276ec, 4}, {0x12e60, 0}, {0x1422c, 3}, {0x27714, 3}}}, native_create_entity, {"ShutDown3d", "LoadModel", "LoadMaterials"}},
    {0x95500, "FreeEntity", {2, Signature::Returns::Nothing, false, {{0xba96c, 1}, {0x27714, 3}}}, native_free_entity, {"FreeAnimTexture"}},
    {0x945f9, "RemoveShip", {1, Signature::Returns::Nothing, false, {{0x279a4, 0}, {0xa8ae4, 1}, {0x7a2cc, 1}, {0x221b8, 1}, {0x27eac, 4}, {0x27714, 3}, {0x12e60, 0}, {0x1422c, 3}, {0x21655, 1}, {0xba96c, 1}, {0x225b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}}}, native_remove_ship, {"AcquireTarget", "FreeAnimTexture", "FreeEntity", "AlertOff", "PickCameraRequest", "ListFreeAll"}},
    {0x92ca0, "ClearBlip", {1, Signature::Returns::Nothing, false}, native_clear_blip},
    {0x70430, "CutEngineering", {1, Signature::Returns::Nothing, false, {{0x27eac, 4}}}, native_cut_engineering, {"ResetPower", "FreeEngineeringLists", "ListFreeAll"}},
    {0x71968, "ResetPower", {1, Signature::Returns::Nothing, false}, native_reset_power},
    {0x71750, "FreeEngineeringLists", {1, Signature::Returns::Nothing, false, {{0x27eac, 4}}}, native_free_engineering_lists, {"ListFreeAll"}},
    {0x70a3c, "FreeEngineering", {1, Signature::Returns::Nothing, false, {{0x27714, 3}}}, native_free_engineering},
    {0x8f619, "DropCameraRequests", {1, Signature::Returns::Nothing, false}, native_drop_camera_requests, {"PickCameraRequest"}},
    {0x8a9c5, "WipeSensorMarker", {1, Signature::Returns::Nothing, false}, native_wipe_sensor_marker},
    {0x7af06, "FreeTextureSwaps", {2, Signature::Returns::Nothing, false, {{0x27eac, 1}, {0x27714, 3}}}, native_free_texture_swaps, {"FreeTexture"}},
    {0x88f50, "FreeTexture", {1, Signature::Returns::Nothing, false, {{0x27714, 3}}}, native_free_texture},
    {0x789b4, "FreeAnim", {1, Signature::Returns::Al, false, {{0x27eac, 3}, {0x12e60, 0}, {0x1422c, 3}, {0x21655, 1}, {0x27714, 3}}}, native_free_anim},
    {0x93a87, "FreeShieldAnim", {1, Signature::Returns::Nothing, false, {{0x27eac, 3}, {0x12e60, 0}, {0x1422c, 3}, {0x21655, 1}, {0x27714, 3}}}, native_free_shield_anim, {"FreeAnim"}},
    {0x85d5c, "FreeTorpedoLauncher", {2, Signature::Returns::Nothing, false, {{0x27eac, 3}, {0x12e60, 0}, {0x1422c, 3}, {0x21655, 1}, {0x27714, 3}, {0xba96c, 1}}}, native_free_torpedo_launcher, {"FreeAnim", "FreeAnimTexture", "StopTorpedoesOf"}},
    {0x872ea, "StopTorpedoesOf", {1, Signature::Returns::Nothing, false}, native_stop_torpedoes_of},
    {0x8879a, "FreePhasers", {2, Signature::Returns::Nothing, false, {{0x279a4, 0}, {0x27eac, 3}, {0x12e60, 0}, {0x1422c, 3}, {0x21655, 1}, {0x27714, 3}, {0xba96c, 1}}}, native_free_phasers, {"FreeAnim", "FreeAnimTexture"}},
    {0x7d070, "DetachTactics", {1, Signature::Returns::Nothing, false, {{0x27eac, 4}, {0x27714, 3}}}, native_detach_tactics, {"FreeTactics", "ListFreeAll"}},
    {0x7cf24, "FreeTactics", {1, Signature::Returns::Nothing, false, {{0x27eac, 4}, {0x27714, 3}}}, native_free_tactics, {"ListFreeAll"}},
    {0x7a2cc, "SetPowerLevel", {1, Signature::Returns::Nothing, false, {{0x16894, 0}, {0x2160c, 2}, {0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_set_power_level, {"BattleStations", "LogMessage"}},
    {0x7a560, "BattleStations", {0, Signature::Returns::Nothing, false, {{0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_battle_stations, {"LogMessage"}},
    {0x7d458, "RunTactics", {1, Signature::Returns::Nothing, false, {{0x27eac, 4}, {0x12e60, 0}, {0x1422c, 3}, {0x8ef28, 1}, {0x8e8c1, 1}}, tactic_handlers}, native_run_tactics, {"ListPushFront", "ListRemove", "ListFreeAll", "ListNodeAlloc", "Random", "LogMessage", "StartEvasion", "PushCameraRequest", "FirePhasers", "FireTorpedoes", "MenuAddEntry", "MenuRemoveEntry", "MenuAddGroup", "MenuEndGroup"}},
    {0x7d59e, "TacticsStep", {1, Signature::Returns::Nothing, false, {{0x27eac, 4}, {0x12e60, 0}, {0x1422c, 3}, {0x8ef28, 1}, {0x8e8c1, 1}}, tactic_handlers}, native_tactics_step, {"ListPushFront", "ListRemove", "ListFreeAll", "ListNodeAlloc", "Random", "LogMessage", "StartEvasion", "PushCameraRequest", "FirePhasers", "FireTorpedoes", "MenuAddEntry", "MenuRemoveEntry", "MenuAddGroup", "MenuEndGroup"}},
    {0x7d9b2, "TacticsEvents", {1, Signature::Returns::Nothing, false, {{0x27eac, 4}, {0x12e60, 0}, {0x1422c, 3}, {0x8ef28, 1}, {0x8e8c1, 1}}, tactic_handlers}, native_tactics_events, {"ListPushFront", "ListRemove", "ListFreeAll", "ListNodeAlloc", "Random", "LogMessage", "StartEvasion", "PushCameraRequest", "FirePhasers", "FireTorpedoes", "MenuAddEntry", "MenuRemoveEntry", "MenuAddGroup", "MenuEndGroup"}},
    {0x7dd74, "TacticsEvent", {1, Signature::Returns::Nothing, false, {{0x27eac, 4}, {0x12e60, 0}, {0x1422c, 3}, {0x8ef28, 1}, {0x8e8c1, 1}}, tactic_handlers}, native_tactics_event, {"ListPushFront", "ListRemove", "ListFreeAll", "ListNodeAlloc", "Random", "LogMessage", "StartEvasion", "PushCameraRequest", "FirePhasers", "FireTorpedoes", "MenuAddEntry", "MenuRemoveEntry", "MenuAddGroup", "MenuEndGroup"}},
    {0x74bb4, "PlaySound", {5, Signature::Returns::Eax, false, {{0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_play_sound},
    {0x75719, "FreeChannel", {1, Signature::Returns::Eax, false, {{0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_free_channel},
    {0x759d9, "SoundBusy", {1, Signature::Returns::Al, false, {{0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_sound_busy},
    {0x75090, "SoundById", {2, Signature::Returns::Nothing, false, {{0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_sound_by_id},
    {0x7515c, "SoundLater", {3, Signature::Returns::Nothing, false, {{0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_sound_later},
    {0x75217, "StopCategory", {1, Signature::Returns::Nothing, false, {{0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_stop_category},
    {0x75383, "SoundAfter", {2, Signature::Returns::Nothing, false, {{0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_sound_after},
    {0x756a4, "SoundService", {0, Signature::Returns::Nothing, false, {{0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_sound_service},
    {0x75451, "ChannelQueues", {0, Signature::Returns::Nothing, false, {{0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_channel_queues},
    {0x752e0, "DelayedSounds", {0, Signature::Returns::Nothing, false, {{0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_delayed_sounds},
    {0xbaacc, "LoadMaterials", {2, Signature::Returns::Nothing, false, {{0x9a7ed, 2}, {0x9a9ce, 2}, {0x9a789, 1}, {0x9a7bf, 1}, {0x9aae3, 2}, {0x9a8fb, 0}, {0x9a767, 0}, {0x9a5b8, 3}, {0x9a5dd, 3}, {0x9a744, 1}, {0x9a660, 0}, {0x9a778, 0}, {0x9a6a0, 0}, {0xb9dc8, 3}}}, native_load_materials},
    {0xb9dc8, "LoadTexture", {3, Signature::Returns::Nothing, false, {{0x9a7ed, 2}, {0x9a9ce, 2}, {0x9a789, 1}, {0x9a7bf, 1}, {0x9aae3, 2}, {0x9a8fb, 0}, {0x9a767, 0}, {0x9a5b8, 3}, {0x9a5dd, 3}, {0x9a744, 1}, {0x9a660, 0}, {0x9a778, 0}, {0x9a6a0, 0}, {0x9a950, 0}}}, native_load_texture, {"DecodeGif", "DecodeLbm", "DecodePcx"}},
    {0xbb0a0, "ReleaseMaterials", {1, Signature::Returns::Nothing, false, {{0x9a7bf, 1}}}, native_release_materials},
    {0xbb2fc, "ReleaseTexture", {1, Signature::Returns::Nothing, false, {{0x9a7bf, 1}}}, native_release_texture},
    {0x28429, "ReadKeyEvent", {0, Signature::Returns::Eax, false, {{0x28500, 0}}}, native_read_key_event},
    {0x6b9c3, "ToggleDelegate", {1, Signature::Returns::Nothing, false, {{0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}, {0x7a2cc, 1}}}, native_toggle_delegate, {"BattleStations", "WeaponsLock", "DelegateScript", "LogMessage", "ToggleWeaponsLock"}},
    {0x6b8c6, "DelegateSlider", {1, Signature::Returns::Nothing, false}, native_delegate_slider},
    {0x794a0, "ToggleWeaponsLock", {0, Signature::Returns::Nothing, false}, native_toggle_weapons_lock, {"WeaponsLock"}},
    {0x6d13c, "WeaponButtonsOff", {0, Signature::Returns::Nothing, false}, native_weapon_buttons_off},
    {0x6d1b4, "WeaponButtonsOn", {0, Signature::Returns::Nothing, false}, native_weapon_buttons_on},
    {0x826a4, "ResetPanelButtons", {0, Signature::Returns::Nothing, false}, native_reset_panel_buttons},
    {0x92b4e, "NewMessageLogs", {0, Signature::Returns::Nothing, false, {{0x276ec, 4}}}, native_new_message_logs},
    {0x6f1f1, "SystemPercent", {1, Signature::Returns::Eax, false}, native_system_percent},
    {0x6f508, "ShieldsPercent", {1, Signature::Returns::Eax, false}, native_shields_percent},
    {0x7435b, "EngineeringVoice", {3, Signature::Returns::Nothing, false, {{0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x276ec, 4}, {0x27714, 3}}}, native_engineering_voice},
    {0xbdc60, "DoubleView", {0, Signature::Returns::Nothing, false}, native_double_view},
    {0x7ea1b, "Tactic7ea1b", {1, Signature::Returns::Nothing, false, {{0x27eac, 4}}}, native_t7ea1b, {"PushCameraRequest"}},
    {0x7ec6f, "Tactic7ec6f", {1, Signature::Returns::Nothing, false, {{0x27eac, 4}}}, native_t7ec6f, {"PushCameraRequest"}},
    {0x7efc6, "Tactic7efc6", {1, Signature::Returns::Nothing, false, {{0x27eac, 4}}}, native_t7efc6, {"PushCameraRequest"}},
    {0x7f2b1, "Tactic7f2b1", {1, Signature::Returns::Nothing, false, {{0x27eac, 63}}}, native_t7f2b1, {"PushCameraRequest"}},
    {0x7fcda, "Tactic7fcda", {1, Signature::Returns::Al, false, {{0x27eac, 63}}}, native_t7fcda},
    {0x7ff9c, "Tactic7ff9c", {1, Signature::Returns::Al, false, {{0x27eac, 4}}}, native_t7ff9c},
    {0x80700, "Tactic80700", {1, Signature::Returns::Al, false, {{0x27eac, 4}}}, native_t80700},
    {0x809d1, "Tactic809d1", {1, Signature::Returns::Al, false, {{0x27eac, 4}}}, native_t809d1},
    {0x80be4, "Tactic80be4", {1, Signature::Returns::Al, false, {{0x27eac, 4}}}, native_t80be4},
    {0x77265, "RedrawSpaceScreen", {0, Signature::Returns::Nothing, false, {{0x237a0, 1}, {0x14964, 1}, {0x1499c, 2}}}, native_redraw_space_screen},
    {0x6ed42, "SetSystemLevels", {3, Signature::Returns::Nothing, false, {{0x27eac, 4}}}, native_set_system_levels},
    {0x9677d, "PassageFrame", {1, Signature::Returns::Nothing, false, {{0x23940, 2}, {0x19dc1, 2}, {0x1a1c6, 1}, {0xc0a56, 1}, {0x148f8, 0}}}, native_passage_frame, {"RedrawSpaceScreen", "SetSystemLevels", "RequestCamera"}},
    {0xb9504, "ViewLayout", {0, Signature::Returns::Nothing, false}, native_view_layout},
    {0xb99b4, "ViewProjection", {1, Signature::Returns::Nothing, false}, native_view_projection},
    {0xb9744, "ViewRectangle", {7, Signature::Returns::Nothing, false}, native_view_rectangle},
    {0xb966c, "ViewDetail", {1, Signature::Returns::Nothing, false}, native_view_detail},
    {0xbcc68, "DepthBuffer", {0, Signature::Returns::Eax, false, {{0x9a7bf, 1}, {0x9a789, 1}}}, native_depth_buffer},
    {0x9a6cf, "ScreenView", {0, Signature::Returns::Nothing, false, {{0x9a7bf, 1}, {0x9a789, 1}, {0x9a6a0, 0}}}, native_screen_view},
    {0x7a4f4, "LoadScreenPicture", {1, Signature::Returns::Nothing, false, {{0x2160c, 2}, {0x16894, 0}, {0x5b1f0, 0}, {0x14874, 4}, {0x21655, 1}}}, native_load_screen_picture},
    {0x79bf4, "ToggleView", {0, Signature::Returns::Nothing, false, {{0x9a7bf, 1}, {0x9a789, 1}, {0x9a6a0, 0}, {0x2160c, 2}, {0x16894, 0}, {0x5b1f0, 0}, {0x14874, 4}, {0x21655, 1}}}, native_toggle_view, {"DrawItems"}},
    {0x7205a, "PowerBars", {1, Signature::Returns::Nothing, false, {{0xb0b03, 3}}}, native_power_bars},
    {0xbeb94, "DecodeGif", {1, Signature::Returns::Eax, false, {{0x9a950, 0}, {0x9a9ce, 2}, {0x9a789, 1}, {0x9a7bf, 1}}}, native_decode_gif},
    {0xbf428, "DecodeLbm", {1, Signature::Returns::Eax, false, {{0x9a950, 0}, {0x9a9ce, 2}, {0x9a789, 1}, {0x9a7bf, 1}, {0x9aae3, 2}}}, native_decode_lbm},
    {0xbfa1c, "DecodePcx", {1, Signature::Returns::Eax, false, {{0x9a950, 0}, {0x9a9ce, 2}, {0x9a789, 1}, {0x9a7bf, 1}, {0x9aae3, 2}}}, native_decode_pcx},
    {0xbccf8, "ShutDown3d", {0, Signature::Returns::Nothing, false, {{0x9a7bf, 1}}}, native_shut_down_3d},
    {0x751e0, "StopTableCategory", {1, Signature::Returns::Nothing, false, {{0x225b8, 1}, {0x22474, 1}}}, native_stop_table_category, {"StopCategory"}},
    {0x71eb4, "PowerReadoutInit", {2, Signature::Returns::Nothing, false}, native_power_readout_init},
    {0x7c71b, "SetFade", {2, Signature::Returns::Nothing, false}, native_set_fade},
    {0x7a497, "FreePresets", {0, Signature::Returns::Nothing, false, {{0x21655, 1}}}, native_free_presets},
    {0x8f36d, "FreeCameraRecords", {0, Signature::Returns::Nothing, false, {{0x27714, 3}}}, native_free_camera_records},
    {0x91c78, "ClearTargetDisplays", {0, Signature::Returns::Nothing, false}, native_clear_target_displays},
    {0x92b94, "FreeMessageLog", {0, Signature::Returns::Nothing, false, {{0x27714, 3}}}, native_free_message_log},
    {0x956e6, "FreeShipList", {0, Signature::Returns::Nothing, false, {{0x27714, 3}, {0x27eac, 4}}}, native_free_ship_list, {"ListFreeAll"}},
    {0x96267, "ShipSlots", {2, Signature::Returns::Nothing, false}, native_ship_slots},
    {0x9640a, "PrintShips", {0, Signature::Returns::Nothing, false, {{0x27eac, 4}}}, native_print_ships},
    {0x96723, "Lookup1680b8", {1, Signature::Returns::Eax, false}, native_lookup1680b8},
    {0x977aa, "ResetMenu", {0, Signature::Returns::Nothing, false, {{0x27714, 3}, {0x27eac, 4}}}, native_reset_menu, {"ListFreeAll"}},
    {0x97f53, "DefaultKeys", {0, Signature::Returns::Nothing, false}, native_default_keys},
    {0xbb638, "ToRenderFrame", {2, Signature::Returns::Nothing, false}, native_to_render_frame},
    {0xbb48c, "SetRenderFlags", {1, Signature::Returns::Nothing, false}, native_set_render_flags},
    {0xbb480, "AddRenderFlags", {1, Signature::Returns::Nothing, false}, native_add_render_flags},
    {0xbd8f0, "SetAmbient", {1, Signature::Returns::Nothing, false}, native_set_ambient},
    {0xbd9bc, "DefaultAmbient", {0, Signature::Returns::Nothing, false}, native_default_ambient},
    {0xba070, "ClearCaches", {0, Signature::Returns::Nothing, false}, native_clear_caches},
    {0x8529c, "FreeStars", {0, Signature::Returns::Nothing, false, {{0x279d0, 1}}}, native_free_stars},
    {0x85b0f, "FreeScannerBuffer", {0, Signature::Returns::Nothing, false, {{0x279d0, 1}}}, native_free_scanner_buffer},
    {0x84e3d, "FreeScreenPictures", {0, Signature::Returns::Nothing, false, {{0x27714, 3}, {0x279d0, 1}, {0x21b24, 2}}}, native_free_screen_pictures},
    {0x852bb, "ScatterStars", {0, Signature::Returns::Nothing, false}, native_scatter_stars},
    {0x85210, "MakeStars", {0, Signature::Returns::Nothing, false, {{0x279e0, 3}, {0xb1b79, 1}, {0x27eac, 3}, {0x12e60, 0}, {0x1422c, 3}}}, native_make_stars, {"ScatterStars"}},
    {0x85a80, "MakeScannerBuffer", {0, Signature::Returns::Nothing, false, {{0x279e0, 3}, {0x27eac, 3}, {0x12e60, 0}, {0x1422c, 3}}}, native_make_scanner_buffer},
    {0x6cf07, "FreeEngineeringScreen", {0, Signature::Returns::Nothing, false, {{0x27714, 3}, {0x279d0, 1}, {0x21b24, 2}}}, native_free_engineering_screen},
    {0x7c45d, "FreeDebris", {0, Signature::Returns::Nothing, false, {{0x27714, 3}, {0x27eac, 4}}}, native_free_debris, {"FreeEntity", "ReleaseModel", "ListFreeAll"}},
    {0x7a9d3, "FreeExplosions", {0, Signature::Returns::Nothing, false, {{0x27714, 3}, {0x27eac, 4}}}, native_free_explosions, {"FreeDebris", "FreeAnim"}},
    {0x7ce40, "FreeAllTactics", {0, Signature::Returns::Nothing, false, {{0x27714, 3}, {0x27eac, 4}}}, native_free_all_tactics, {"FreeTactics", "ResetMenu", "ListFreeAll"}},
    {0x7cd62, "DefaultSubmeshes", {1, Signature::Returns::Nothing, false}, native_default_submeshes},
    {0x7cfdf, "AttachTactics", {2, Signature::Returns::Nothing, false, {{0x27eac, 2}}}, native_attach_tactics, {"LoadTacticsFile"}},
    {0x86f39, "SystemGaugeA", {2, Signature::Returns::Nothing, false}, native_system_gauge_a},
    {0x888b2, "SystemGaugeB", {2, Signature::Returns::Nothing, false}, native_system_gauge_b},
    {0x894b4, "SensorsInit", {0, Signature::Returns::Nothing, false}, native_sensors_init},
    {0x8955b, "SensorRecord", {3, Signature::Returns::Nothing, false}, native_sensor_record},
    {0x8f250, "MakeCameraRecords", {0, Signature::Returns::Nothing, false, {{0x276ec, 4}, {0x27714, 3}, {0x27eac, 3}, {0x12e60, 0}, {0x1422c, 3}}}, native_make_camera_records},
    {0x8f86e, "PlaceCamera", {0, Signature::Returns::Nothing, false}, native_place_camera},
    {0x8faf8, "CameraOutOfShips", {0, Signature::Returns::Nothing, false}, native_camera_out_of_ships},
    {0x786bc, "LoadAnim", {1, Signature::Returns::Eax, false, {{0x276ec, 4}, {0x2160c, 2}, {0x27eac, 4}, {0x12e60, 0}, {0x1422c, 3}}}, native_load_anim},
    {0x78c4a, "UnpackAnim", {2, Signature::Returns::Nothing, false, {{0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_unpack_anim},
    {0x93a0d, "LoadShieldAnim", {2, Signature::Returns::Nothing, false, {{0x276ec, 4}, {0x2160c, 2}, {0x27714, 3}, {0x27eac, 4}, {0x12e60, 0}, {0x1422c, 3}}}, native_load_shield_anim},
    {0x94bc4, "PlaceShip", {2, Signature::Returns::Nothing, false}, native_place_ship},
    {0x94c31, "TurnShip", {4, Signature::Returns::Nothing, false}, native_turn_ship},
    {0x962ea, "PlaceBlips", {0, Signature::Returns::Nothing, false}, native_place_blips},
    {0x96c73, "ScaleModel", {2, Signature::Returns::Nothing, false}, native_scale_model},
    {0x7a941, "LoadExplosions", {0, Signature::Returns::Nothing, false, {{0x276ec, 4}, {0x2160c, 2}, {0x27714, 3}, {0x27eac, 4}, {0x12e60, 0}, {0x1422c, 3}}}, native_load_explosions, {"UnpackPicture"}},
    {0x85b38, "MakePhaserEmitter", {2, Signature::Returns::Nothing, false, {{0x276ec, 4}, {0x2160c, 2}, {0x27714, 3}, {0x27eac, 4}, {0x12e60, 0}, {0x1422c, 3}}}, native_make_phaser_emitter, {"NewAnimTexture", "AttachAnimTexture", "UnpackPicture", "LoadModel", "LoadMaterials"}},
    {0x79164, "FullSliders", {0, Signature::Returns::Nothing, false}, native_full_sliders},
    {0x79303, "RaiseShields", {1, Signature::Returns::Nothing, false, {{0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_raise_shields, {"ButtonPicture", "LogMessage", "SoundById", "SoundAfter"}},
    {0x7a025, "ChoosePowerLevel", {1, Signature::Returns::Nothing, false, {{0x16894, 0}, {0x2160c, 2}, {0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_choose_power_level, {"BattleStations", "SoundById", "ButtonPicture", "DrawClearedBox"}},
    {0x882a1, "MakePhaserBanks", {2, Signature::Returns::Al, false, {{0x276ec, 4}, {0x2160c, 2}, {0x27714, 3}, {0x27eac, 4}, {0x12e60, 0}, {0x1422c, 3}}}, native_make_phaser_banks, {"UnpackPicture", "LoadModel", "LoadMaterials"}},
    {0x84cd6, "LoadScreenPictures", {0, Signature::Returns::Nothing, false, {{0x279d0, 1}, {0x21b24, 2}, {0x279a8, 3}, {0x21aa9, 2}, {0x42d80, 1}, {0x276ec, 4}, {0x21b52, 2}, {0x27eac, 3}, {0x12e60, 0}, {0x1422c, 3}}}, native_load_screen_pictures},
    {0x84ec5, "ShowSpaceScreen", {0, Signature::Returns::Nothing, false, {{0x35064, 1}, {0x279a4, 0}, {0x1499c, 2}, {0x9a7bf, 1}, {0x9a789, 1}, {0x9a6a0, 0}, {0x2769f, 0}, {0x28149, 0}, {0xb1b79, 1}}}, native_show_space_screen, {"ScreenView"}},
    {0x964d2, "ShipKindOf", {2, Signature::Returns::Eax, false}, native_ship_kind_of},
    {0x932db, "ShipDescriptions", {0, Signature::Returns::Nothing, false, {{0x27eac, 4}}}, native_ship_descriptions, {"LogMessage"}},
    {0x88da0, "LoadPictureTexture", {1, Signature::Returns::Eax, false, {{0x9a7ed, 2}, {0x9a8fb, 0}, {0x9a950, 0}, {0x9a9ce, 2}, {0x9a789, 1}, {0x9a7bf, 1}, {0x9aae3, 2}, {0x276ec, 4}, {0x27714, 3}}}, native_load_picture_texture, {"DecodeGif", "DecodeLbm", "DecodePcx"}},
    {0x7aa35, "LoadTextureSet", {1, Signature::Returns::Eax, false, {{0x9a7ed, 2}, {0x9a8fb, 0}, {0x9a950, 0}, {0x9a9ce, 2}, {0x9a789, 1}, {0x9a7bf, 1}, {0x9aae3, 2}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}, {0x12e60, 0}, {0x1422c, 3}, {0x279a4, 0}}}, native_load_texture_set, {"LoadPictureTexture"}},
    {0x9ab62, "StrCmpWrap", {2, Signature::Returns::Eax, false}, native_str_cmp_wrap},
    {0xbb1c4, "FindModel", {1, Signature::Returns::Eax, false}, native_find_model},
    {0xbcbdc, "Start3d", {0, Signature::Returns::Eax, false, {{0x9a789, 1}, {0x9a7bf, 1}}}, native_start3d, {"DepthBuffer"}},
    {0xc0384, "BuildShadeTable", {0, Signature::Returns::Nothing, false}, native_build_shade_table},
    {0xbd8b0, "SetLightColour", {3, Signature::Returns::Nothing, false}, native_set_light_colour, {"BuildShadeTable"}},
    {0xbd8fc, "AddDirectionLight", {3, Signature::Returns::Eax, false}, native_add_direction_light},
    {0xbd970, "AddPointLight", {3, Signature::Returns::Eax, false}, native_add_point_light},
    {0xc065c, "BuildColourCube", {0, Signature::Returns::Nothing, false}, native_build_colour_cube},
    {0xbfca0, "BuildBlendTable", {0, Signature::Returns::Nothing, false}, native_build_blend_table},
    {0xbfff4, "BuildFadeTable", {0, Signature::Returns::Nothing, false}, native_build_fade_table},
    {0xc01f4, "BuildHazeTable", {3, Signature::Returns::Nothing, false}, native_build_haze_table},
    {0xc00c8, "Set3dPalette", {1, Signature::Returns::Nothing, false, {{0xc04b8, 1}}}, native_set3d_palette, {"BuildColourCube", "BuildBlendTable", "BuildFadeTable", "BuildHazeTable", "SetLightColour"}},
    {0x70513, "MakeEngineering", {1, Signature::Returns::Eax, false, {{0x276ec, 4}, {0x27eac, 4}, {0x12e60, 0}, {0x1422c, 3}}}, native_make_engineering, {"PowerReadoutInit"}},
    {0x70a96, "EngineeringLists", {1, Signature::Returns::Nothing, false, {{0x276ec, 4}, {0x27eac, 4}, {0x12e60, 0}, {0x1422c, 3}}}, native_engineering_lists, {"ListPushBack", "ListNodeAlloc"}},
    {0x76240, "SystemsFull", {1, Signature::Returns::Nothing, false}, native_systems_full},
    {0x70220, "EngineeringReadouts", {1, Signature::Returns::Nothing, false, {{0x276ec, 4}, {0x27eac, 4}, {0x12e60, 0}, {0x1422c, 3}}}, native_engineering_readouts, {"EngineeringLists", "ResetPower", "ListPushBack", "ListNodeAlloc"}},
    {0x708ba, "ScaleSystems", {3, Signature::Returns::Nothing, false}, native_scale_systems},
    {0x76705, "CutSystems", {3, Signature::Returns::Nothing, false}, native_cut_systems},
    {0x76794, "LevelSystems", {3, Signature::Returns::Nothing, false}, native_level_systems},
    {0x76aea, "RepairAll", {1, Signature::Returns::Nothing, false}, native_repair_all},
    {0x7696e, "RunHookEffects", {1, Signature::Returns::Al, false, {{0xa92ee, 6}, {0x63278, 2}, {0x23940, 2}, {0x14964, 1}, {0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_run_hook_effects, {"ScriptEffects", "AlertOff", "AlertOn", "RedrawSpaceScreen"}},
    {0x78e8c, "InstallSpaceHandlers", {0, Signature::Returns::Nothing, false}, native_install_space_handlers},
    {0x13b74, "GameClock", {0, Signature::Returns::Eax, false}, native_game_clock},
    {0x14840, "SetClip", {4, Signature::Returns::Nothing, false, {{0x35064, 1}}}, native_set_clip},
    {0x28274, "MouseTrackOn", {0, Signature::Returns::Nothing, false}, native_mouse_track_on},
    {0x28294, "MouseTrackOff", {0, Signature::Returns::Nothing, false}, native_mouse_track_off},
    {0x8f5ed, "ClearTargetSlot", {0, Signature::Returns::Nothing, false}, native_clear_target_slot},
    {0x28834, "PanelInit", {1, Signature::Returns::Nothing, false}, native_panel_init},
    {0x29621, "AddSliders", {4, Signature::Returns::Nothing, false}, native_add_sliders},
    {0x298dc, "AddLabels", {4, Signature::Returns::Nothing, false}, native_add_labels},
    {0x29a2e, "AddHotspots", {4, Signature::Returns::Nothing, false}, native_add_hotspots},
    {0x29b70, "AddButtons", {4, Signature::Returns::Nothing, false}, native_add_buttons},
    {0x29cde, "AddToggles", {4, Signature::Returns::Nothing, false}, native_add_toggles},
    {0x29e6a, "AddAreas", {4, Signature::Returns::Nothing, false}, native_add_areas},
    {0x29f96, "AddArea", {3, Signature::Returns::Nothing, false}, native_add_area},
    {0x2a0a1, "AddDropAreas", {4, Signature::Returns::Nothing, false}, native_add_drop_areas},
    {0x2a2d8, "AddLists", {4, Signature::Returns::Nothing, false}, native_add_lists},
    {0x2a479, "AddPicture", {3, Signature::Returns::Nothing, false}, native_add_picture},
    {0x2a6cf, "AddFrame", {3, Signature::Returns::Nothing, false}, native_add_frame},
    {0x2a7cb, "AddButton", {3, Signature::Returns::Nothing, false}, native_add_button},
    {0x2aa87, "AddMeter", {3, Signature::Returns::Nothing, false}, native_add_meter},
    {0x2ab93, "RingWidgets", {3, Signature::Returns::Nothing, false}, native_ring_widgets},
    {0x83436, "BuildSpacePanels", {0, Signature::Returns::Al, false, {{0x276ec, 4}, {0x27eac, 4}, {0x12e60, 0}, {0x1422c, 3}}}, native_build_space_panels, {"PanelInit", "AddSliders", "AddLabels", "AddHotspots", "AddButtons", "AddToggles", "AddAreas", "AddArea", "AddDropAreas", "AddLists", "AddPicture", "AddFrame", "AddButton", "AddMeter", "RingWidgets", "SystemGaugeA", "SystemGaugeB", "InstallSpaceHandlers"}},
    {0xa0da4, "LoadEncounters", {1, Signature::Returns::Eax, false, {{0xb0b03, 4}, {0x2160c, 2}, {0x21655, 1}, {0x276ec, 4}, {0x27eac, 4}, {0x12e60, 0}, {0x1422c, 3}}}, native_load_encounters, {"ListPushBack", "ListNodeAlloc"}},
    {0x95595, "NewShipLists", {0, Signature::Returns::Nothing, false, {{0x27714, 3}, {0x276ec, 4}, {0x27eac, 4}, {0x12e60, 0}, {0x1422c, 3}, {0xb0b03, 4}, {0x2160c, 2}, {0x21655, 1}}}, native_new_ship_lists, {"ListFreeAll", "LoadEncounters", "ListPushBack", "ListNodeAlloc"}},
    {0x27a08, "StrDup", {1, Signature::Returns::Eax, false, {{0x276ec, 4}}}, native_str_dup},
    {0x93ac8, "CreateShip", {4, Signature::Returns::Eax, false, {{0x12e60, 0}, {0x1422c, 3}, {0x2160c, 2}, {0x21f54, 3}, {0x276ec, 4}, {0x27714, 3}, {0x279a4, 0}, {0x27eac, 4}, {0x9a5b8, 3}, {0x9a5dd, 3}, {0x9a607, 3}, {0x9a660, 0}, {0x9a6a0, 0}, {0x9a744, 1}, {0x9a767, 0}, {0x9a778, 0}, {0x9a789, 1}, {0x9a7bf, 1}, {0x9a7ed, 2}, {0x9a8fb, 0}, {0x9a950, 0}, {0x9a9ce, 2}, {0x9aae3, 2}, {0xb9dc8, 3}}}, native_create_ship, {"AttachAnimTexture", "AttachTactics", "CreateEntity", "DecodeGif", "DecodeLbm", "DecodePcx", "DefaultSubmeshes", "EngineeringLists", "EngineeringReadouts", "FindModel", "ListNodeAlloc", "ListPushBack", "LoadMaterials", "LoadModel", "LoadPictureTexture", "LoadShieldAnim", "LoadTextureSet", "MakeEngineering", "MakePhaserBanks", "MakePhaserEmitter", "NewAnimTexture", "PowerReadoutInit", "ResetPower", "ShutDown3d", "SubmeshProgram", "UnpackPicture"}},
    {0x95753, "SetupEncounter", {1, Signature::Returns::Nothing, false, {{0x12e60, 0}, {0x1422c, 3}, {0x14964, 1}, {0x1499c, 2}, {0x16894, 0}, {0x2160c, 2}, {0x21f54, 3}, {0x221b8, 1}, {0x22350, 2}, {0x22474, 1}, {0x225b8, 1}, {0x226b0, 2}, {0x22708, 5}, {0x22828, 4}, {0x234a4, 0}, {0x237a0, 1}, {0x23940, 2}, {0x276ec, 4}, {0x27714, 3}, {0x279a4, 0}, {0x27eac, 4}, {0x63278, 2}, {0x9a5b8, 3}, {0x9a5dd, 3}, {0x9a607, 3}, {0x9a660, 0}, {0x9a6a0, 0}, {0x9a744, 1}, {0x9a767, 0}, {0x9a778, 0}, {0x9a789, 1}, {0x9a7bf, 1}, {0x9a7ed, 2}, {0x9a8fb, 0}, {0x9a950, 0}, {0x9a9ce, 2}, {0x9aae3, 2}, {0xa908e, 1}, {0xa92ee, 6}, {0xb0b03, 3}, {0xb9dc8, 3}, {0xc04b8, 1}}}, native_setup_encounter, {"AlertOff", "AlertOn", "AttachAnimTexture", "AttachTactics", "BattleStations", "BuildBlendTable", "BuildColourCube", "BuildFadeTable", "BuildHazeTable", "BuildShadeTable", "ButtonPicture", "CameraAnglesMatrix", "CameraPosition", "ChoosePowerLevel", "CreateEntity", "CreateShip", "DecodeGif", "DecodeLbm", "DecodePcx", "DefaultSubmeshes", "DelegateScript", "DrawClearedBox", "Engage", "EngineeringLists", "EngineeringReadouts", "FindModel", "GameClock", "ListFreeAll", "ListNodeAlloc", "ListPushBack", "LoadMaterials", "LoadModel", "LoadPictureTexture", "LoadShieldAnim", "LoadTextureSet", "LogMessage", "Lookup1680b8", "MakeEngineering", "MakePhaserBanks", "MakePhaserEmitter", "NewAnimTexture", "PlaceBlips", "PlaceShip", "PlaySound", "PowerReadoutInit", "PrintShips", "RedrawPanels", "RedrawSpaceScreen", "RepairAll", "ResetPower", "RestartTactics", "RunHookEffects", "ScaleModel", "ScaleSystems", "ScriptEffects", "Set3dPalette", "SetFade", "SetLightColour", "ShipKindOf", "ShipSlots", "ShutDown3d", "SoundById", "SoundLater", "StrDup", "SubmeshProgram", "TurnShip", "UnpackPicture"}},
    // the combat options screen, F1 (space/help.cpp)
    {0x97fec, "HelpKeyName", {1, Signature::Returns::Eax, false}, native_help_key_name},
    {0x98288, "HelpKeyRows", {0, Signature::Returns::Nothing, false}, native_help_key_rows},
    {0x99555, "HelpKeyRow", {4, Signature::Returns::Nothing, false}, native_help_key_row},
    {0x99b33, "HelpKeyRowError", {1, Signature::Returns::Nothing, false}, native_help_key_row_error},
    {0x99f74, "HelpSwitch", {5, Signature::Returns::Nothing, false}, native_help_switch},
    {0x9a0cc, "HelpDetailLines", {0, Signature::Returns::Nothing, false}, native_help_detail_lines},
    {0x9a1f3, "HelpSound", {1, Signature::Returns::Nothing, false, {{0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_help_sound, {"PlaySound"}},
    {0x99a56, "HelpDuplicates", {0, Signature::Returns::Al, false, {{0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_help_duplicates, {"HelpSound"}},
    {0x99c17, "HelpSwitchPress", {1, Signature::Returns::Nothing, false, {{0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_help_switch_press, {"HelpSound", "SoundById"}},
    {0x9a277, "HelpSaveOptions", {0, Signature::Returns::Nothing, false, {{0xb0b03, 3}, {0xb0d1e, 2}, {0xb1123, 4}, {0xb0f7e, 1}, {0x27eac, 4}}}, native_help_save_options},
    {0x9980f, "HelpButtonPress", {1, Signature::Returns::Al, false, {{0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}, {0xb0b03, 3}, {0xb0d1e, 2}, {0xb1123, 4}, {0xb0f7e, 1}}}, native_help_button_press, {"HelpSound", "HelpDuplicates", "HelpSaveOptions"}},
    {0x98042, "HelpOpen", {0, Signature::Returns::Nothing, false, {{0x279a8, 3}, {0x23ce6, 3}, {0x2421e, 4}, {0x20d30, 1}, {0x1be4d, 2}, {0x240f2, 2}, {0x279d0, 1}, {0x9a7bf, 1}, {0x9a789, 1}, {0x9a6a0, 0}}}, native_help_open, {"ScreenView", "HelpKeyRows"}},
    {0x996e9, "HelpClose", {0, Signature::Returns::Nothing, false, {{0x9a7bf, 1}, {0x9a789, 1}, {0x9a6a0, 0}, {0x237a0, 1}, {0x14964, 1}, {0x1499c, 2}}}, native_help_close, {"ScreenView", "RedrawSpaceScreen"}},
    {0x98384, "HelpLoop", {0, Signature::Returns::Nothing, false, {{0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}, {0xb0b03, 3}, {0xb0d1e, 2}, {0xb1123, 4}, {0xb0f7e, 1}, {0x27bff, 1}, {0x2769f, 0}, {0x28500, 0}}}, native_help_loop, {"HelpSound", "HelpSwitchPress", "HelpButtonPress", "HelpKeyRows", "ReadKeyEvent", "SoundService", "SoundById", "ObjectEffectsOn", "ObjectChain", "CreateShip", "LogMessage"}},
    {0x97e30, "HelpScreen", {0, Signature::Returns::Nothing, false, {{0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}, {0xb0b03, 3}, {0xb0d1e, 2}, {0xb1123, 4}, {0xb0f7e, 1}, {0x21f54, 3}, {0x148f8, 0}, {0x27bff, 1}, {0x2769f, 0}, {0x28500, 0}}}, native_help_screen, {"HelpOpen", "HelpLoop", "HelpClose", "PlaySound"}},
    {0x9a387, "LoadOptions", {0, Signature::Returns::Nothing, false, {{0xb0b03, 3}, {0xb0d1e, 2}, {0xb0dcd, 4}, {0xb0f7e, 1}, {0x27eac, 3}, {0x12e60, 0}, {0x1422c, 3}}}, native_load_options},
    {0x6231d, "ReleaseBridgeSounds", {1, Signature::Returns::Nothing, false, {{0xa908e, 1}, {0x240f2, 2}, {0x279d0, 1}, {0x24090, 1}, {0x1bdea, 1}, {0x221b8, 1}}}, native_release_bridge_sounds},
    {0x7d0c1, "LoadTacticsFile", {1, Signature::Returns::Eax, false, {{0x276ec, 4}, {0x27eac, 4}, {0x12e60, 0}, {0x1422c, 3}, {0x2160c, 2}, {0x27714, 3}}}, native_load_tactics_file, {"ListPushFront"}},
    {0x8166c, "RoomSetup", {0, Signature::Returns::Al, false, {{0x12e60, 0}, {0x1422c, 3}, {0x14964, 1}, {0x1499c, 2}, {0x16894, 0}, {0x1bdea, 1}, {0x2160c, 2}, {0x21655, 1}, {0x21aa9, 2}, {0x21b24, 2}, {0x21b52, 2}, {0x21f54, 3}, {0x221b8, 1}, {0x22350, 2}, {0x22474, 1}, {0x225b8, 1}, {0x226b0, 2}, {0x22708, 5}, {0x22828, 4}, {0x234a4, 0}, {0x237a0, 1}, {0x23940, 2}, {0x24090, 1}, {0x240f2, 2}, {0x2769f, 0}, {0x276ec, 4}, {0x27714, 3}, {0x279a4, 0}, {0x279a8, 3}, {0x279d0, 1}, {0x279e0, 3}, {0x27eac, 4}, {0x28149, 0}, {0x35064, 1}, {0x42d80, 1}, {0x63278, 2}, {0x9a5b8, 3}, {0x9a5dd, 3}, {0x9a607, 3}, {0x9a660, 0}, {0x9a6a0, 0}, {0x9a744, 1}, {0x9a767, 0}, {0x9a778, 0}, {0x9a789, 1}, {0x9a7bf, 1}, {0x9a7ed, 2}, {0x9a8fb, 0}, {0x9a950, 0}, {0x9a9ce, 2}, {0x9aae3, 2}, {0xa908e, 1}, {0xa92ee, 6}, {0xb0b03, 3}, {0xb0d1e, 2}, {0xb0dcd, 4}, {0xb0f7e, 1}, {0xb1b79, 1}, {0xb9dc8, 3}, {0xc04b8, 1}}}, native_room_setup, {"AddArea", "AddAreas", "AddButton", "AddButtons", "AddDirectionLight", "AddDropAreas", "AddFrame", "AddHotspots", "AddLabels", "AddLists", "AddMeter", "AddPicture", "AddRenderFlags", "AddSliders", "AddToggles", "AlertOff", "AlertOn", "AttachAnimTexture", "AttachTactics", "BattleStations", "BuildBlendTable", "BuildColourCube", "BuildFadeTable", "BuildHazeTable", "BuildShadeTable", "BuildSpacePanels", "ButtonPicture", "CameraAnglesMatrix", "CameraPosition", "ChoosePowerLevel", "CreateEntity", "CreateShip", "DecodeGif", "DecodeLbm", "DecodePcx", "DefaultKeys", "DefaultSubmeshes", "DelegateScript", "DepthBuffer", "DrawClearedBox", "Engage", "EngineeringLists", "EngineeringReadouts", "FindModel", "GameClock", "InstallSpaceHandlers", "ListFreeAll", "ListNodeAlloc", "ListPushBack", "ListPushFront", "LoadEncounters", "LoadExplosions", "LoadMaterials", "LoadModel", "LoadOptions", "LoadPictureTexture", "LoadScreenPictures", "LoadShieldAnim", "LoadTacticsFile", "LoadTextureSet", "LogMessage", "Lookup1680b8", "MakeCameraRecords", "MakeEngineering", "MakePhaserBanks", "MakePhaserEmitter", "MakeScannerBuffer", "MakeStars", "MouseTrackOn", "NewAnimTexture", "NewShipLists", "PanelInit", "PlaceBlips", "PlaceShip", "PlaySound", "PowerReadoutInit", "PrintShips", "RedrawPanels", "RedrawSpaceScreen", "ReleaseBridgeSounds", "RepairAll", "ResetPower", "RestartTactics", "RingWidgets", "RunHookEffects", "ScaleModel", "ScaleSystems", "ScatterStars", "ScreenView", "ScriptEffects", "SensorsInit", "Set3dPalette", "SetAmbient", "SetClip", "SetFade", "SetLightColour", "SetupEncounter", "ShipKindOf", "ShipSlots", "ShowSpaceScreen", "ShutDown3d", "SoundById", "SoundLater", "Start3d", "StrDup", "SubmeshProgram", "SystemGaugeA", "SystemGaugeB", "SystemGauges", "TurnShip", "UnpackPicture", "ViewRectangle", "WeaponReadouts"}},
    {0x8136a, "RoomTeardown", {0, Signature::Returns::Al, false, {{0x12e60, 0}, {0x1422c, 3}, {0x21655, 1}, {0x21b24, 2}, {0x221b8, 1}, {0x22350, 2}, {0x22474, 1}, {0x225b8, 1}, {0x226b0, 2}, {0x22708, 5}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x279a4, 0}, {0x279d0, 1}, {0x27eac, 4}, {0x7a2cc, 1}, {0x9a7bf, 1}, {0xa8ae4, 1}, {0xba96c, 1}}}, native_room_teardown, {"KillEvent", "AcquireTarget", "AlertOff", "ChooseTarget", "ClearTargetDisplays", "FreeAllTactics", "FreeAnim", "FreeAnimTexture", "FreeCameraRecords", "FreeDebris", "FreeEntity", "FreeExplosions", "FreeMessageLog", "FreePresets", "FreeScannerBuffer", "FreeScreenPictures", "FreeShipList", "FreeStars", "FreeTactics", "GameClock", "ListFreeAll", "MouseTrackOff", "PickCameraRequest", "PlaceBlips", "PlaySound", "RedrawPanels", "ReleaseModel", "RemoveShip", "ResetMenu", "SelectTarget", "ShutDown3d"}},
    {0x80e90, "CombatRoom", {0, Signature::Returns::Eax, false}, native_combat_room},
    {0x71e95, "Empty71e95", {0, Signature::Returns::Nothing, false}, native_empty71e95},
    {0x75682, "Empty75682", {0, Signature::Returns::Nothing, false}, native_empty75682},
    {0x75693, "Empty75693", {0, Signature::Returns::Nothing, false}, native_empty75693},
    {0x76fb9, "KillEvent", {1, Signature::Returns::Nothing, false, {{0x14964, 1}, {0x1499c, 2}, {0x221b8, 1}, {0x22350, 2}, {0x22474, 1}, {0x225b8, 1}, {0x226b0, 2}, {0x22708, 5}, {0x22828, 4}, {0x234a4, 0}, {0x237a0, 1}, {0x23940, 2}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}, {0x63278, 2}, {0xa26ec, 2}}}, native_kill_event, {"AlertOff", "AlertOn", "RedrawPanels", "RedrawSpaceScreen", "ScriptEffects"}},
    {0x97545, "Engage", {1, Signature::Returns::Nothing, false, {{0x27eac, 2}}}, native_engage, {"RestartTactics", "DelegateScript", "ListFreeAll"}},
    {0x7e149, "RestartTactics", {1, Signature::Returns::Nothing, false, {{0x27eac, 4}}}, native_restart_tactics, {"ListFreeAll"}},
    {0x333ad, "UnpackPicture", {4, Signature::Returns::Nothing, false}, native_unpack_picture},
    {0x971aa, "MenuRebuild", {0, Signature::Returns::Nothing, false, {{0x27eac, 4}}}, native_menu_rebuild, {"ListFreeAll", "ListPushBack", "DrawCaptionButton"}},
    {0x9705a, "MenuAddGroup", {1, Signature::Returns::Nothing, false, {{0x276ec, 4}}}, native_menu_add_group, {"MenuRebuild"}},
    {0x970d5, "MenuEndGroup", {1, Signature::Returns::Nothing, false, {{0x27714, 3}}}, native_menu_end_group, {"MenuRebuild", "ListRemove"}},
    {0x96eea, "MenuAddEntry", {1, Signature::Returns::Nothing, false, {{0x276ec, 4}}}, native_menu_add_entry, {"MenuRebuild"}},
    {0x96f8d, "MenuRemoveEntry", {1, Signature::Returns::Nothing, false, {{0x27714, 3}}}, native_menu_remove_entry, {"MenuRebuild", "ListRemove"}},
    {0x96e6e, "MenuOpenGroup", {1, Signature::Returns::Nothing, false}, native_menu_open_group, {"MenuRebuild"}},
    {0x96ea7, "MenuCloseGroup", {1, Signature::Returns::Nothing, false}, native_menu_close_group, {"MenuRebuild"}},
    {0x9694c, "TargetArrow", {0, Signature::Returns::Nothing, false, {}}, native_target_arrow},
    {0x951c1, "CycleTarget", {1, Signature::Returns::Eax, false}, native_cycle_target, {"ChooseTarget"}},
    {0x84f9c, "ObjectUnderMouse", {1, Signature::Returns::Eax, false}, native_object_under_mouse},
    {0x91175, "CameraAboveShips", {0, Signature::Returns::Nothing, false}, native_camera_above_ships},
    {0x90537, "CameraLookAtPoint", {0, Signature::Returns::Al, false}, native_camera_look_at_point},
    {0x907ae, "CameraFlyIn", {0, Signature::Returns::Al, false}, native_camera_fly_in},
    {0x8fe75, "CameraSavedViewRequest", {0, Signature::Returns::Al, false}, native_camera_saved_view_request},
    {0x9014c, "CameraBeside", {4, Signature::Returns::Nothing, false}, native_camera_beside},
    {0x8ff60, "CameraBesideLeft", {0, Signature::Returns::Al, false}, [](NativeCall& c) { return native_camera_beside_mode(c, 0x1000, false); }},
    {0x8ffdb, "CameraBesideRight", {0, Signature::Returns::Al, false}, [](NativeCall& c) { return native_camera_beside_mode(c, 0x3000, true); }},
    {0x90059, "CameraBesideTop", {0, Signature::Returns::Al, false}, [](NativeCall& c) { return native_camera_beside_mode(c, 0, false); }},
    {0x900d1, "CameraBesideBottom", {0, Signature::Returns::Al, false}, [](NativeCall& c) { return native_camera_beside_mode(c, 0x2000, false); }},
    {0x90a80, "CameraCircleBeside", {0, Signature::Returns::Al, false}, [](NativeCall& c) { return native_camera_circle(c, false); }},
    {0x90b67, "CameraCircleBehind", {0, Signature::Returns::Al, false}, [](NativeCall& c) { return native_camera_circle(c, true); }},
    {0x90e5f, "CameraHold", {0, Signature::Returns::Al, false}, native_camera_hold},
    {0x910df, "CameraHold2", {0, Signature::Returns::Al, false}, native_camera_hold},
    {0x9112a, "CameraHold3", {0, Signature::Returns::Al, false}, native_camera_hold},
    {0x8fe04, "CameraFront", {0, Signature::Returns::Al, false}, native_camera_front},
    {0x90eaa, "CameraOverShoulder", {0, Signature::Returns::Al, false}, native_camera_over_shoulder},
    {0x8e5a1, "MayCollide", {2, Signature::Returns::Al, false}, native_may_collide},
    {0x8e045, "SmoothSteering", {5, Signature::Returns::Nothing, false}, native_smooth_steering},
    {0x8c55b, "SteerTowards", {3, Signature::Returns::Nothing, false}, native_steer_towards},
    {0x8b634, "ShipMotion", {1, Signature::Returns::Nothing, false, {{0x27eac, 1}}}, native_ship_motion, {"LogMessage", "StartExplosion", "ShieldDamage", "DestroyShip"}},
    {0x73452, "SystemPower", {2, Signature::Returns::Nothing, false}, native_system_power},
    {0x73afc, "SystemRepair", {2, Signature::Returns::Nothing, false}, native_system_repair},
    {0x7382e, "SystemUnits", {2, Signature::Returns::Nothing, false}, native_system_units},
    {0x73f02, "SystemRestore", {2, Signature::Returns::Nothing, false}, native_system_restore},
    {0x74703, "GaugeWanted", {2, Signature::Returns::Nothing, false}, native_gauge_wanted},
    {0x74653, "GaugeWorking", {2, Signature::Returns::Nothing, false}, native_gauge_working},
    {0x727c6, "EngineeringUpdate", {1, Signature::Returns::Nothing, false, {{0xb0b03, 3}, {0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_engineering_update, {"ComputerEngineer"}},
    {0x94c83, "ShipFrame", {1, Signature::Returns::Nothing, false, {{0x93831, 1}, {0x27eac, 4}, {0x12e60, 0}, {0x1422c, 3}, {0x8ef28, 1}, {0x8e8c1, 1}}, tactic_handlers}, native_ship_frame,
     {"PassageFrame", "RunTactics", "EngineeringUpdate", "ShipTactics", "ShipMotion", "ObjectEffectsOn", "ObjectChain", "EffectTimer", "ExplosionEffect", "FadeEffect", "DetonationCountdown", "PhaserBeams", "DestroyShip", "AcquireTarget", "MenuAddEntry", "MenuRemoveEntry", "MenuAddGroup", "MenuEndGroup"}},
    {0x92bc8, "LogMessage", {2, Signature::Returns::Nothing, false, {{0x276ec, 4}}}, native_log_message},
    {0x91368, "SelectTarget", {1, Signature::Returns::Nothing, false, {{0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_select_target},
    {0x9268d, "ScannerStatus", {0, Signature::Returns::Nothing, false, {{0x27eac, 2}, {0xb0b03, 4}}}, native_scanner_status},
    {0x86fac, "WeaponReadouts", {1, Signature::Returns::Nothing, false, {{0xb0b03, 3}}}, native_weapon_readouts},
    {0x88919, "SystemGauges", {1, Signature::Returns::Nothing, false, {{0xb0b03, 3}}}, native_system_gauges},
    {0x794f3, "WeaponsLock", {1, Signature::Returns::Nothing, false, {{0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_weapons_lock, {"ShipEvent"}},
    {0x895f9, "SensorDisplay", {0, Signature::Returns::Nothing, false}, native_sensor_display, {"WeaponsLock"}},
    {0x8b3cc, "SensorTorpedoes", {0, Signature::Returns::Nothing, false}, native_sensor_torpedoes},
    {0x89c4b, "SensorPositions", {2, Signature::Returns::Nothing, false}, native_sensor_positions},
    {0x8acd7, "SensorTrail", {3, Signature::Returns::Nothing, false}, native_sensor_trail},
    {0x89ef5, "SensorMarks", {2, Signature::Returns::Nothing, false}, native_sensor_marks},
    {0x897a2, "SensorGrid", {2, Signature::Returns::Nothing, false}, native_sensor_grid},
    {0x34e62, "DrawLine", {5, Signature::Returns::Nothing, false}, native_draw_line},
    {0x6fe95, "SensorEfficiency", {1, Signature::Returns::Eax, false}, native_sensor_efficiency},
    {0x87185, "RetargetTorpedo", {1, Signature::Returns::Eax, false, {{0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_retarget_torpedo},
    {0x8aac1, "HitSide", {2, Signature::Returns::Eax, false}, native_hit_side},
    {0x868ee, "Torpedoes", {0, Signature::Returns::Nothing, false, {{0x27eac, 4}, {0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}}}, native_torpedoes, {"ObjectChain", "StartExplosion", "ShieldHit", "TorpedoDamage"}},
    {0x86e55, "HomingStep", {1, Signature::Returns::Eax, false}, native_homing_step},
    {0x7b030, "SwapTexture", {2, Signature::Returns::Nothing, false, {{0x27eac, 4}, {0x12e60, 0}, {0x1422c, 3}, {0x279a4, 0}}}, native_swap_texture},
    {0x7c614, "FadeEffect", {1, Signature::Returns::Nothing, false}, native_fade_effect, {"SelectTarget", "AcquireTarget"}},
    {0x87b0c, "PhaserBeams", {1, Signature::Returns::Nothing, false, {}}, native_phaser_beams, {"DrawPhasers", "FreeAnimTexture"}},
    {0x87ec7, "DrawPhasers", {1, Signature::Returns::Nothing, false, {{0x27eac, 4}}}, native_draw_phasers, {"ShieldHit", "ShieldDamage", "ObjectChain"}},
    {0x7b1c7, "DestroyShip", {1, Signature::Returns::Nothing, false, {{0xa5939, 2}, {0xa27a7, 2}, {0x276ec, 4}, {0x27eac, 3}, {0x12e60, 0}, {0x1422c, 3}, {0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x27714, 3}}}, native_destroy_ship, {"ListPushFront", "StartExplosion", "LogMessage", "ObjectChain", "ShieldDamage", "ShipEvent", "PushCameraRequest", "NewAnimTexture", "AttachAnimTexture", "ScriptEffects", "LoadModel", "CreateEntity"}},
    {0x749e7, "PartsOnDeck", {2, Signature::Returns::Eax, false, {}}, native_parts_on_deck, {"ListPushFront"}},
    {0x74897, "PickPart", {1, Signature::Returns::Eax, false, {{0x27eac, 1}}}, native_pick_part},
    {0x6e572, "Concussion", {1, Signature::Returns::Eax, false, {{0xb0b03, 3}}}, native_concussion, {"PickPart", "LogMessage"}},
    {0x6eca1, "ShieldLeak", {2, Signature::Returns::Eax, false}, native_shield_leak},
    {0x6ff5f, "ShipCondition", {1, Signature::Returns::Eax, false}, native_ship_condition},
    {0x6f793, "DamageVoice", {1, Signature::Returns::Nothing, false, {{0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_damage_voice},
    {0x7821d, "StrongestShield", {1, Signature::Returns::Eax, false, {{0x27eac, 3}}}, native_strongest_shield},
    {0x78046, "WeakestShield", {1, Signature::Returns::Eax, false, {{0x27eac, 3}}}, native_weakest_shield},
    {0x78137, "FaceStrongShield", {1, Signature::Returns::Nothing, false}, native_face_strong_shield, {"StrongestShield"}},
    {0x77ee9, "FlankWeakShield", {2, Signature::Returns::Nothing, false}, native_flank_weak_shield, {"WeakestShield"}},
    {0x7831d, "SuddenImpact", {1, Signature::Returns::Nothing, false, {{0x27eac, 2}}}, native_sudden_impact, {"FirePhasers", "FireTorpedoes"}},
    {0x77eaf, "WarpAway", {1, Signature::Returns::Nothing, false, {{0x8e8c1, 1}}}, native_warp_away},
    {0x7d55e, "DelegateScript", {1, Signature::Returns::Nothing, false, {{0x27eac, 1}}}, native_delegate_script},
    {0x7865d, "AlertOff", {0, Signature::Returns::Nothing, false, {}}, native_alert_off, {"RedrawPanels"}},
    {0x785e7, "AlertOn", {0, Signature::Returns::Nothing, false, {}}, native_alert_on},
    {0x95059, "ChooseTarget", {1, Signature::Returns::Eax, false}, native_choose_target, {"SelectTarget"}},
    {0x78440, "AcquireTarget", {1, Signature::Returns::Nothing, false}, native_acquire_target, {"ChooseTarget"}},
    {0x87374, "CanFire", {2, Signature::Returns::Al, false}, native_can_fire},
    {0x88bfa, "PhaserAccuracy", {1, Signature::Returns::Eax, false}, native_phaser_accuracy},
    {0x8743d, "FirePhasers", {1, Signature::Returns::Nothing, false, {{0x7a2cc, 1}, {0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_fire_phasers, {"WeaponsLock", "LogMessage", "AlertOn", "ShipEvent", "PushCameraRequest", "NewAnimTexture", "AttachAnimTexture"}},
    {0x86edf, "LauncherOffset", {3, Signature::Returns::Nothing, false}, native_launcher_offset},
    {0x87290, "TorpedoTube", {2, Signature::Returns::Eax, false}, native_torpedo_tube},
    {0x85e1a, "FireTorpedoes", {3, Signature::Returns::Nothing, false, {{0x27eac, 1}, {0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}}}, native_fire_torpedoes, {"AlertOn", "FirePhasers", "ShipEvent", "PushCameraRequest"}},
    {0x768b7, "FightStanding", {1, Signature::Returns::Eax, false}, native_fight_standing},
    {0x770b2, "ShipEvent", {2, Signature::Returns::Nothing, false, {{0xa5939, 2}, {0xa27a7, 2}}}, native_ship_event, {"ScriptEffects"}},
    {0x76b95, "ShipStatus", {1, Signature::Returns::Nothing, false, {}}, native_ship_status, {"FightStanding", "ShipEvent", "HurtEntries", "ScriptEffects"}},
    {0x8f45c, "PushCameraRequest", {3, Signature::Returns::Nothing, false, {{0x27eac, 1}}}, native_push_camera_request},
    {0x890c0, "NewAnimTexture", {2, Signature::Returns::Eax, false, {{0x27eac, 4}, {0x276ec, 4}, {0x27714, 3}}}, native_new_anim_texture},
    {0x8941b, "FreeAnimTexture", {1, Signature::Returns::Nothing, false, {{0x27eac, 1}, {0x27714, 3}}}, native_free_anim_texture},
    {0x88fa4, "FindMaterial", {2, Signature::Returns::Eax, false}, native_find_material},
    {0x8927c, "AttachAnimTexture", {3, Signature::Returns::Al, false}, native_attach_anim_texture},
    {0x7703a, "HurtEntries", {1, Signature::Returns::Nothing, false, {{0xa26ec, 2}}}, native_hurt_entries, {"ScriptEffects"}},
    {0x6e650, "CoreDamage", {2, Signature::Returns::Nothing, false, {{0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_core_damage, {"LogMessage", "PushCameraRequest", "SwapTexture", "DestroyShip", "ShipStatus"}},
    {0x76c68, "ClearScriptRequest", {0, Signature::Returns::Nothing, false}, native_clear_script_request},
    {0x76ca6, "ScriptEffects", {0, Signature::Returns::Al, false, {{0x63278, 2}, {0x23940, 2}, {0x14964, 1}, {0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_script_effects, {"AlertOff", "AlertOn", "RedrawSpaceScreen"}},
    {0x7bd96, "WreckFrame", {0, Signature::Returns::Nothing, false, {{0xba96c, 1}, {0x27714, 3}, {0x23940, 2}, {0x27eac, 4}, {0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}}}, native_wreck_frame, {"KillEvent", "ListRemove", "FreeEntity", "RemoveShip", "ObjectChain", "FreeAnimTexture", "CycleTarget"}},
    {0x8512e, "EnemyEscaped", {0, Signature::Returns::Nothing, false, {{0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_enemy_escaped, {"AlertOff"}},
    {0x91ebb, "TargetDisplay", {1, Signature::Returns::Nothing, false, {{0x148f8, 0}, {0xb0b03, 4}}}, native_target_display, {"MessageLogDisplay"}},
    {0x92cc3, "MessageLogDisplay", {1, Signature::Returns::Nothing, false, {}}, native_message_log_display},
    {0x933cd, "RelativeAngles", {4, Signature::Returns::Nothing, false}, native_relative_angles},
    {0x93538, "FacingSystem", {2, Signature::Returns::Eax, false}, native_facing_system},
    {0x91889, "PlayerReadings", {2, Signature::Returns::Nothing, false}, native_player_readings},
    {0x91aa7, "EnemyReadings", {2, Signature::Returns::Nothing, false}, native_enemy_readings},
    {0x833f1, "ClearPanelArea", {0, Signature::Returns::Nothing, false}, native_clear_panel_area, {"ClearRows", "MarkDirtyRows"}},
    {0x827c4, "SpaceStart", range_signature({{0x27a54, 1}, {0x27af4, 1}, {0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}, {0x82859}, -0x40), native_space_start},
    {0x82859, "SpacePanel", range_signature({{0xb0b03, 3}}, {0x82915}, 0), native_space_panel, {"ClearPanelArea"}},
    {0x82c57, "SpaceLeave", range_signature({{0x22ce4, 1}}, {0x82859, 0x82c97}, 0), native_space_leave, {"TargetDisplay", "AlertOff"}},
    {0x82915, "SpaceFrame", space_frame_signature(), native_space_frame,
     {"ClearRows", "MarkDirtyRows", "UpdateStars", "BeginFrame", "UpdateCamera", "ShipFrame", "EnemyEscaped", "WreckFrame", "Torpedoes",
      "SensorDisplay", "WeaponReadouts", "SystemGauges", "TargetDisplay", "SelfDestructCountdown", "ScannerStatus", "SpaceInput", "DestroyShip"}},
    {0x7c834, "SelfDestructCountdown", {0, Signature::Returns::Nothing, false, {{0xb0b03, 4}, {0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_self_destruct_countdown, {"DestroyShip", "MarkDirtyRows"}},
    {0x82e27, "SpaceInput", {1, Signature::Returns::Al, false, {{0x7a2cc, 1}, {0x27bff, 1}, {0x225b8, 1}, {0x22350, 2}, {0x27eac, 4}, {0x27b5e, 1}, {0x6aa01, 0}, {0x14964, 1}, {0x1499c, 2}, {0x6ad1a, 0}, {0x6abeb, 0}, {0x221b8, 1}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}}, space_input_handlers}, native_space_input, {"ToggleDelegate", "FlightKeys", "ChooseTarget", "MarkDirtyRows", "ObjectUnderMouse", "MenuOpenGroup", "MenuCloseGroup"}},
    {0x8c86c, "FlightKeys", {1, Signature::Returns::Nothing, false, {{0x7a2cc, 1}, {0x28500, 0}, {0x978e4, 0}, {0x97e30, 0}, {0x27eac, 4}, {0x9a7bf, 1}, {0x9a789, 1}, {0x9a6a0, 0}, {0x2160c, 2}, {0x16894, 0}, {0x5b1f0, 0}, {0x14874, 4}, {0x21655, 1}, {0x8e8c1, 1}, {0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}}}, native_flight_keys, {"ToggleView", "ToggleDelegate", "FirePhasers", "FireTorpedoes", "DestroyShip", "CycleCamera", "TurnCamera", "CycleTarget", "SensorZoomIn"}},
    {0x6d830, "ShieldDamage", {3, Signature::Returns::Nothing, false, {{0xb0b03, 5}, {0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_shield_damage, {"ListFreeAll", "StartExplosion", "SwapTexture", "LogMessage", "PartsOnDeck", "PickPart", "Concussion", "DamageVoice", "ShipStatus", "PushCameraRequest", "CoreDamage"}},
    {0x6def7, "TorpedoDamage", {2, Signature::Returns::Nothing, false, {{0xb0b03, 4}, {0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_torpedo_damage, {"SwapTexture", "LogMessage", "DestroyShip", "PartsOnDeck", "PickPart", "Concussion", "DamageVoice", "ShipStatus", "PushCameraRequest", "CoreDamage"}},
    {0x7ca4d, "DetonationCountdown", {1, Signature::Returns::Nothing, false, {}}, native_detonation_countdown, {"LogMessage", "DestroyShip"}},
    {0x7a6e0, "StartExplosion", {1, Signature::Returns::Nothing, false, {{0x27eac, 4}, {0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}}}, native_start_explosion, {"NewAnimTexture", "AttachAnimTexture"}},
    {0x93642, "ShieldHit", {3, Signature::Returns::Nothing, false, {{0x27eac, 4}, {0x33bda, 3}, {0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}}}, native_shield_hit, {"PushCameraRequest", "NewAnimTexture", "AttachAnimTexture"}},
    {0x7a826, "ExplosionEffect", {1, Signature::Returns::Nothing, false, {{0x27eac, 4}}}, native_explosion_effect, {"ObjectChain", "SwapTexture", "FreeAnimTexture"}},
    {0x93831, "ShieldEffect", {1, Signature::Returns::Nothing, false, {{0x27eac, 4}}}, native_shield_effect, {"ObjectChain", "FreeAnimTexture"}},
    {0x75adc, "ComputerEngineer", {1, Signature::Returns::Nothing, false, {{0x27eac, 3}, {0x12e60, 0}, {0x1422c, 3}, {0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}}}, native_computer_engineer, {"EngineerDecides", "EnemyCondition", "LogMessage"}},
    {0x75d5e, "EngineerDecides", {2, Signature::Returns::Eax, false, {{0x27eac, 2}}}, native_engineer_decides, {"DestroyShip"}},
    {0x75c38, "EnemyCondition", {1, Signature::Returns::Eax, false, {{0x27eac, 2}}}, native_enemy_condition},
    {0x77324, "ShipTactics", {1, Signature::Returns::Nothing, false, {{0xb0b03, 3}, {0x27eac, 4}, {0x12e60, 0}, {0x1422c, 3}, {0x8ef28, 1}, {0x8e8c1, 1}}, tactic_handlers}, native_ship_tactics, {"RunTactics", "FireTorpedoes", "FirePhasers", "AcquireTarget", "SelectTarget", "AlertOff", "AlertOn", "WarpAway", "SuddenImpact", "FaceStrongShield", "DelegateScript", "FlankWeakShield", "MenuAddEntry", "MenuRemoveEntry", "MenuAddGroup", "MenuEndGroup"}},
    {0x7adc9, "ObjectEffectsOn", {1, Signature::Returns::Nothing, false, {{0x27eac, 3}, {0x12e60, 0}, {0x1422c, 3}}}, native_object_effects_on},
    {0x7acea, "ObjectEffectsOff", {1, Signature::Returns::Nothing, false}, native_object_effects_off},
    {0x7c78b, "EffectTimer", {1, Signature::Returns::Nothing, false, {{0x225b8, 1}, {0x221b8, 1}, {0x22350, 2}, {0x226b0, 2}, {0x22708, 5}, {0x22474, 1}, {0x22828, 4}, {0x234a4, 0}, {0x276ec, 4}, {0x27714, 3}, {0x27eac, 4}}}, native_effect_timer},
    {0x72df2, "PowerPlant", {1, Signature::Returns::Nothing, false, {{0x7435b, 3}}}, native_power_plant},
    {0x8bc67, "MoveShip", {2, Signature::Returns::Nothing, false}, native_move_ship},
    {0x8dbbf, "PushSpeedSample", {3, Signature::Returns::Al, false}, native_push_speed_sample},
    {0x8dcb5, "EngineLoad", {1, Signature::Returns::Nothing, false}, native_engine_load},
    {0x8e3f7, "ApplyTurn", {1, Signature::Returns::Nothing, false}, native_apply_turn},
    {0x8dd84, "EngineSpeed", {1, Signature::Returns::Nothing, false}, native_engine_speed},
    {0x350ce, "VLine", {4, Signature::Returns::Nothing, false}, native_vline},
    {0x35106, "HLine", {4, Signature::Returns::Nothing, false}, native_hline},
    {0x14a94, "ClearRows", {5, Signature::Returns::Nothing, false}, native_clear_rows},
    {0x345ba, "MarkDirtyRows", {4, Signature::Returns::Nothing, false}, native_mark_dirty_rows},
    {0x85356, "UpdateStars", {0, Signature::Returns::Nothing, false}, native_update_stars},
    {0x853ab, "MoveStars", {1, Signature::Returns::Nothing, false}, native_move_stars},
    {0x858a6, "CameraTurn", {1, Signature::Returns::Nothing, false}, native_camera_turn},
    {0xb80bc, "AngleOf", {2, Signature::Returns::Eax, false}, native_angle_of},
    {0x3508c, "PutPixel", {3, Signature::Returns::Nothing, false}, native_put_pixel},
    {0xb77d0, "LookAlong", {2, Signature::Returns::Nothing, false}, native_look_along},
    {0xb79a8, "AnglesOf", {4, Signature::Returns::Nothing, false}, native_angles_of},
    {0xb7bf0, "BasisFrom", {3, Signature::Returns::Nothing, false}, native_basis_from},
    {0xb94d8, "CameraAngles", {3, Signature::Returns::Nothing, false}, native_camera_angles},
    {0xb96f8, "CameraAnglesMatrix", {3, Signature::Returns::Nothing, false}, native_camera_angles_matrix},
    {0xb96b0, "CameraPosition", {1, Signature::Returns::Nothing, false}, native_camera_position},
};

}  // namespace

void add_natives(Shadow& shadow, const std::map<std::string, Shadow::Mode>& modes) {
  // Some addresses have more than one native (a step alone, or with the steps below it joined):
  // the one named in `modes` is the one used there.
  std::map<uint32_t, int> named;
  for (const Known& k : kNatives)
    if (modes.count(k.name)) ++named[k.address];
  // A native's callees with those of the natives it runs (and theirs).
  // (Natives may run each other in a cycle — destruction and damage — so each is gathered once.)
  std::vector<const Known*> seen;
  std::function<void(const Known&, Signature&)> gather = [&](const Known& k, Signature& sig) {
    for (const Known* v : seen)
      if (v == &k) return;
    seen.push_back(&k);
    for (const Signature::Callee& c : k.sig.callees) {
      bool have = false;
      for (Signature::Callee& d : sig.callees)
        if (d.address == c.address) {
          have = true;
          d.args = std::max(d.args, c.args);  // variadic callees: the most arguments any caller passes
        }
      if (!have) sig.callees.push_back(c);
    }
    for (const char* name : k.runs)
      for (const Known& sub : kNatives)
        if (std::string(sub.name) == name) gather(sub, sig);
  };
  for (const Known& k : kNatives) {
    auto it = modes.find(k.name);
    if (it == modes.end()) {
      if (named.count(k.address)) continue;
      it = modes.find("*");
    }
    Signature sig = k.sig;
    sig.callees.clear();
    seen.clear();
    gather(k, sig);
    shadow.add(k.address, k.name, sig, k.fn, it == modes.end() ? Shadow::Mode::Off : it->second);
  }
}

}  // namespace afu::dos
