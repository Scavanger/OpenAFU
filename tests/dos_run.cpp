// SPDX-License-Identifier: GPL-3.0-or-later
// Runs the original game without a window for a given time and saves the picture as a
// PPM image. Used to check the machine on a computer without a display.
//   afu-dos-run STTNG.OVL write-folder seconds out.ppm data-folder...
// AFU_COMPARE_LIMIT=n: compare each shadowed function at most n times.
// Environment: AFU_EVENTS="ms:m:x:y:buttons,ms:k:scancode,ms:shot,..." injects mouse moves/clicks,
// key scan codes, extra pictures (out.ppm.<ms>.ppm) and machine snapshots ("ms:n", out.ppm.<ms>.snap)
// at the given game times.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <map>
#include <thread>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "afu/dos/dos_machine.h"
#include "afu/dos/scene3d.h"
#include "afu/dos/shadow.h"

int main(int argc, char** argv) {
  if (argc < 6) {
    std::fprintf(stderr, "usage: %s STTNG.OVL write-folder seconds out.ppm data-folder...\n", argv[0]);
    return 2;
  }
  afu::dos::Config cfg;
  cfg.program = argv[1];
  cfg.write_folder = argv[2];
  for (int i = 5; i < argc; ++i) cfg.data_folders.emplace_back(argv[i]);
  cfg.log_calls = std::getenv("AFU_LOG") != nullptr;
  if (const char* g = std::getenv("AFU_GAME")) {  // the player's copy: folder, CD drive or CD image
    std::string report;
    cfg.game = afu::dos::GameFiles::detect(g, report);
    std::fprintf(stderr, "game: %s\n", report.c_str());
    if (!cfg.game) return 1;
    if (const char* out = std::getenv("AFU_SAVEDIR")) {  // write the game's STTNG.DIR (as found or made)
      auto f = cfg.game->open("sttng.dir");
      std::vector<uint8_t> d(f ? size_t(f->size()) : 0);
      if (f) f->read(d.data(), d.size());
      std::FILE* o = std::fopen(out, "wb");
      std::fwrite(d.data(), 1, d.size(), o);
      std::fclose(o);
    }
  }
  cfg.log_files = std::getenv("AFU_FILES") != nullptr;
  cfg.skip_title = std::getenv("AFU_SKIPTITLE") != nullptr;
  cfg.log_all_voices = std::getenv("AFU_VOICES") != nullptr;
  cfg.log = [](const std::string& line) { std::fprintf(stderr, "log: %s\n", line.c_str()); };
  double seconds = std::atof(argv[3]);  // "+n": n seconds after the loaded state's time
  const uint32_t ipms = std::getenv("AFU_IPMS") ? uint32_t(std::atoi(std::getenv("AFU_IPMS"))) : 50000;
  afu::dos::DosMachine m(cfg);
  if (const char* st = std::getenv("AFU_LOAD")) m.load_state(st); else m.boot();
  std::fprintf(stderr, "game clock: %08x, starting at %.1f s\n", m.game_clock(), m.game_time_ms() / 1000.0);
  // Native functions (AFU_NATIVE=shadow|replace): checked against the original, report at the end.
  afu::dos::Shadow shadow(m);
  if (const char* nv = std::getenv("AFU_NATIVE")) {
    shadow.set_log([](const std::string& line) { std::fprintf(stderr, "log: %s\n", line.c_str()); });
    if (const char* lim = std::getenv("AFU_COMPARE_LIMIT")) shadow.set_compare_limit(std::strtoull(lim, nullptr, 10));
    // AFU_NATIVE=shadow|replace|off for all natives; AFU_NATIVE_ONE=<name> replaces one of them;
    // AFU_NATIVE_SET="name=mode,name=mode" sets several.
    const std::string all(nv);
    std::map<std::string, afu::dos::Shadow::Mode> modes{
        {"*", all == "replace" ? afu::dos::Shadow::Mode::Replace : all == "off" ? afu::dos::Shadow::Mode::Off : afu::dos::Shadow::Mode::Shadow}};
    if (const char* one = std::getenv("AFU_NATIVE_ONE")) modes[one] = afu::dos::Shadow::Mode::Replace;
    if (const char* set = std::getenv("AFU_NATIVE_SET")) {
      std::string list(set);
      for (size_t at = 0; at < list.size();) {
        size_t end = list.find(',', at);
        if (end == std::string::npos) end = list.size();
        const std::string item = list.substr(at, end - at);
        const size_t eq = item.find('=');
        if (eq != std::string::npos) {
          const std::string mode = item.substr(eq + 1);
          modes[item.substr(0, eq)] = mode == "replace" ? afu::dos::Shadow::Mode::Replace
                                      : mode == "off"   ? afu::dos::Shadow::Mode::Off
                                                        : afu::dos::Shadow::Mode::Shadow;
        }
        at = end + 1;
      }
    }
    afu::dos::add_natives(shadow, modes);
  }
  if (argv[3][0] == '+') seconds += m.game_time_ms() / 1000.0;
  if (std::getenv("AFU_NOSKIP")) m.set_skip_waiting(false);
  // AFU_TITLEPROBE: the title card's animation frame each time its loop polls the keyboard.
  if (std::getenv("AFU_TITLEPROBE")) {
    m.cpu().add_probe(0x13f90 + 0x7ff0000, [&m](afu::machine::Cpu& c) {
      const uint32_t sp = c.mem.read32(c.seg[afu::machine::SS].base + c.r[afu::machine::EBP] - 0xc);
      std::fprintf(stderr, "%9.0f title frame %d of %d, flags %x\n", m.game_time_ms(), int(c.mem.read32(sp + 0x8c)),
                   int(c.mem.read32(sp + 0x94)), c.mem.read32(sp + 0x38));
    });
  }
  // AFU_R3D=scale[:replace]: native 3D drawing (scene3d.h). Each "ms:g" event writes, from the last
  // complete frame, <out>.<ms>.orig.ppm (the game's back buffer), .r1.ppm (redrawn at 1x over it, with
  // a count of differing pixels) and .rN.ppm (redrawn at N x over an enlarged copy).
  static afu::dos::Scene3D scene(m.memory(), 0x7ff0000);
  int r3d_scale = 0;
  if (const char* r = std::getenv("AFU_R3D")) {
    r3d_scale = std::atoi(r);
    if (!scene.attach(m.cpu(), std::string(r).find("replace") != std::string::npos))
      std::fprintf(stderr, "3d: unknown program version, not attached\n");
  }
  // AFU_FLUSHLOG: for each screen update, how many polygons the rasterizer got, by kind
  // (mode/translucent), so gaps in the 3D and polygons Scene3D leaves to the original show.
  if (std::getenv("AFU_FLUSHLOG")) {
    static std::map<std::string, int> kinds;
    m.cpu().add_probe(0xbcd70 + 0x7ff0000, [](afu::machine::Cpu& c) {
      const uint32_t sp = c.seg[afu::machine::SS].base + c.r[afu::machine::ESP];
      const uint32_t flags = c.mem.read32(sp + 12), shade = c.mem.read32(sp + 20);
      char k[32];
      std::snprintf(k, sizeof k, "m%u%s", flags & 0x1f, shade > 0xff ? "t" : "");
      ++kinds[k];
    });
    m.cpu().add_probe(0x343ee + 0x7ff0000, [&m](afu::machine::Cpu&) {
      std::string line;
      for (auto& [k, n] : kinds) line += " " + k + "=" + std::to_string(n);
      std::fprintf(stderr, "%9.0f flush:%s\n", m.game_time_ms(), line.empty() ? " none" : line.c_str());
      kinds.clear();
    });
  }
  // AFU_POLYS=n: print the first n polygons handed to the 3D rasterizer (0xbcd70, cdecl:
  // vertices, material, flags, count, shade), with every vertex as 7 dwords.
  if (const char* pn = std::getenv("AFU_POLYS")) {
    static int left = std::atoi(pn);
    m.cpu().add_probe(0xbcd70 + 0x7ff0000, [&m](afu::machine::Cpu& c) {
      if (left <= 0) return;
      --left;
      const uint32_t sp = c.seg[afu::machine::SS].base + c.r[afu::machine::ESP];
      auto arg = [&](int k) { return c.mem.read32(sp + 4 + 4 * uint32_t(k)); };
      const uint32_t v = arg(0), n = arg(3);
      std::fprintf(stderr, "%9.0f poly mat=%x flags=%x n=%u shade=%x:", m.game_time_ms(), arg(1), arg(2), n, arg(4));
      if ((arg(2) & 0x1f) != 7) {
        std::fprintf(stderr, " material[");
        for (uint32_t k = 0; k < 8; ++k) std::fprintf(stderr, " %x", c.mem.read32(arg(1) + 4 * k));
        std::fprintf(stderr, " ]");
      }
      for (uint32_t i = 0; i < n && i < 12; ++i) {
        std::fprintf(stderr, " [");
        for (int k = 0; k < 7; ++k) std::fprintf(stderr, "%s%d", k ? " " : "", int(c.mem.read32(v + i * 0x1c + uint32_t(k) * 4)));
        std::fprintf(stderr, "]");
      }
      std::fprintf(stderr, "\n");
    });
  }
  // AFU_SPANS=n: the first n span-filler calls of textured mode 5 (0xd5c34): the polygon set-up
  // record at [0x236f50] (fields +0x14 .. +0xe8) to learn the lighting/texture addressing.
  if (const char* sn = std::getenv("AFU_SPANS")) {
    static int left = std::atoi(sn);
    m.cpu().add_probe(0xd5c34 + 0x7ff0000, [&m](afu::machine::Cpu& c) {
      if (left <= 0) return;
      --left;
      const uint32_t rec = c.mem.read32(0x236f50 + 0x7ff0000);
      std::fprintf(stderr, "span rec=%x:", rec);
      for (uint32_t o = 0x14; o <= 0xe8; o += 4) std::fprintf(stderr, " %x=%x", o, c.mem.read32(rec + o));
      std::fprintf(stderr, " | c4=%x cc=%x b4=%x b8=%x ac=%x d8=%x\n", c.mem.read32(0x2370c4 + 0x7ff0000),
                   c.mem.read32(0x2370cc + 0x7ff0000), c.mem.read32(0x2370b4 + 0x7ff0000), c.mem.read32(0x2370b8 + 0x7ff0000),
                   c.mem.read32(0x2370ac + 0x7ff0000), c.mem.read32(0x2370d8 + 0x7ff0000));
    });
  }
  // Probes (AFU_PROBE="a3ff5,a26ec"): print the registers whenever the game reaches these original addresses,
  // and the dword at +0x14 of every register that points at readable memory (script records keep an id there).
  // AFU_TRACE_INPUTS=addr: list what a routine (an original address) reads that it did not write
  // first, from its entry to its return: <write-folder>/inputs.<addr>.txt (address, value).
  static afu::machine::ReadTracer tracer;
  if (const char* ti = std::getenv("AFU_TRACE_INPUTS")) {
    const uint32_t orig = uint32_t(std::stoul(ti, nullptr, 16));
    const std::string out = std::string(argv[2]) + "/inputs." + ti + ".txt";
    m.cpu().add_probe(orig + 0x7ff0000, [&m, orig, out](afu::machine::Cpu& c) {
      if (c.mem.tracer()) return;
      std::fprintf(stderr, "%9.0f tracing the inputs of %x\n", m.game_time_ms(), orig);
      c.mem.set_tracer(&tracer);
      const uint32_t sp = c.seg[afu::machine::SS].base + c.r[afu::machine::ESP];
      c.watch_return(c.mem.read32(sp), c.r[afu::machine::ESP] + 4, [&m, out](afu::machine::Cpu& c2) {
        c2.mem.set_tracer(nullptr);
        std::vector<std::pair<uint32_t, uint8_t>> v(tracer.inputs.begin(), tracer.inputs.end());
        std::sort(v.begin(), v.end());
        if (FILE* f = std::fopen(out.c_str(), "w")) {
          for (auto& [a, b] : v) std::fprintf(f, "%08x %02x\n", a, b);
          std::fclose(f);
        }
        std::fprintf(stderr, "%9.0f inputs: %zu bytes -> %s\n", m.game_time_ms(), v.size(), out.c_str());
      });
    });
  }
  // AFU_SNAP_AT=addr: at the first entry of that original routine, write every mapped page and the
  // stack pointer to <write-folder>/arena.<addr>.bin (for running native code on its own).
  if (const char* sa = std::getenv("AFU_SNAP_AT")) {
    const uint32_t orig = uint32_t(std::stoul(sa, nullptr, 16));
    const std::string out = std::string(argv[2]) + "/arena." + sa + ".bin";
    m.cpu().add_probe(orig + 0x7ff0000, [&m, out](afu::machine::Cpu& c) {
      static bool done = false;
      if (done) return;
      done = true;
      if (FILE* f = std::fopen(out.c_str(), "wb")) {
        const uint32_t esp = c.r[afu::machine::ESP];
        const uint32_t clock = c.mem.read32(0x7ff0000 + 0x159554);
        std::fwrite("AFUARENA", 1, 8, f);
        std::fwrite(&esp, 4, 1, f);
        std::fwrite(&clock, 4, 1, f);
        size_t pages = 0;
        c.mem.for_each_page([&](uint32_t a, const uint8_t* p) {
          std::fwrite(&a, 4, 1, f);
          std::fwrite(p, 1, afu::machine::Memory::kPageSize, f);
          ++pages;
        });
        std::fclose(f);
        std::fprintf(stderr, "%9.0f arena: %zu pages, esp %08x -> %s\n", m.game_time_ms(), pages, esp, out.c_str());
      }
    });
  }
  if (const char* pr = std::getenv("AFU_PROBE")) {
    std::string list = pr;
    for (size_t p = 0; p < list.size();) {
      size_t q = list.find(',', p);
      const uint32_t orig = uint32_t(std::stoul(list.substr(p, q - p), nullptr, 16));
      m.cpu().add_probe(orig + 0x7ff0000, [&m, orig](afu::machine::Cpu& c) {
        std::fprintf(stderr, "%9.0f probe %x eax=%08x edx=%08x ebx=%08x ecx=%08x", m.game_time_ms(), orig, c.r[0], c.r[2], c.r[3], c.r[1]);
        try {
          const uint32_t sp = c.seg[afu::machine::SS].base + c.r[afu::machine::ESP];
          std::fprintf(stderr, " stack");
          for (uint32_t k = 0; k < 9; ++k) std::fprintf(stderr, " %x", c.mem.read32(sp + 4 * k));
        } catch (...) {}
        for (int k : {0, 2, 3, 1}) {
          try { std::fprintf(stderr, " [%d+14]=%x", k, c.mem.read32(c.r[k] + 0x14)); } catch (...) {}
        }
        // registers that point at text (Watcom passes the first four arguments in eax, edx, ebx, ecx)
        for (int k : {0, 2, 3, 1}) {
          try {
            const uint32_t base = c.seg[afu::machine::DS].base + c.r[k];
            std::string t;
            for (uint32_t n = 0; n < 200; ++n) {
              const uint8_t ch = c.mem.read8(base + n);
              if (ch == 0) break;
              if (ch < 32 || ch > 126) { t.clear(); break; }
              t += char(ch);
            }
            if (t.size() >= 3) std::fprintf(stderr, " text[%d]=\"%s\"", k, t.c_str());
          } catch (...) {}
        }
        std::fprintf(stderr, "\n");
      });
      p = q == std::string::npos ? list.size() : q + 1;
    }
  }
  auto save = [&](const std::string& path) {
    std::vector<uint32_t> px;
    int w = 0, h = 0;
    m.frame(px, w, h);
    std::FILE* f = std::fopen(path.c_str(), "wb");
    std::fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (uint32_t c : px) { uint8_t rgb[3] = {uint8_t(c >> 16), uint8_t(c >> 8), uint8_t(c)}; std::fwrite(rgb, 1, 3, f); }
    std::fclose(f);
  };
  // Machine snapshot for the lockstep check (format AFURAW02, read by tests/machine_lockstep.cpp):
  // "AFURAW02", u32 runs; per run u32 address, u32 size, u8 has_data, data if has_data (else zero);
  // u32 eax ebx ecx edx esi edi ebp esp eip eflags cs ds es fs gs ss, gdt base, gdt limit;
  // u16 fpu control, status word, tag word; 8 x 10 bytes physical x87 registers 0..7.
  auto snapshot = [&](const std::string& path) {
    using namespace afu::machine;
    std::FILE* f = std::fopen(path.c_str(), "wb");
    std::fwrite("AFURAW02", 1, 8, f);
    struct Run { uint32_t addr, size; bool data; std::vector<const uint8_t*> pages; };
    std::vector<Run> runs;
    m.memory().for_each_page([&](uint32_t a, const uint8_t* p) {
      bool data = false;
      for (uint32_t i = 0; i < Memory::kPageSize && !data; ++i) data = p[i] != 0;
      if (!runs.empty() && runs.back().addr + runs.back().size == a && runs.back().data == data) {
        runs.back().size += Memory::kPageSize;
        runs.back().pages.push_back(p);
      } else runs.push_back({a, Memory::kPageSize, data, {p}});
    });
    uint32_t n = uint32_t(runs.size());
    std::fwrite(&n, 4, 1, f);
    for (const Run& r : runs) {
      std::fwrite(&r.addr, 4, 1, f); std::fwrite(&r.size, 4, 1, f);
      uint8_t d = r.data; std::fwrite(&d, 1, 1, f);
      if (r.data) for (const uint8_t* p : r.pages) std::fwrite(p, 1, Memory::kPageSize, f);
    }
    Cpu& c = m.cpu();
    uint32_t regs[18] = {c.r[EAX], c.r[EBX], c.r[ECX], c.r[EDX], c.r[ESI], c.r[EDI], c.r[EBP], c.r[ESP], c.eip, c.eflags,
                         c.seg[CS].selector, c.seg[DS].selector, c.seg[ES].selector, c.seg[FS].selector, c.seg[GS].selector,
                         c.seg[SS].selector, c.gdt_base, c.gdt_limit};
    std::fwrite(regs, 4, 18, f);
    uint16_t fw[3] = {c.fpu.control, c.fpu.status_word(), c.fpu.tag_word()};
    std::fwrite(fw, 2, 3, f);
    for (int i = 0; i < 8; ++i) { uint8_t b[10]; Fpu::to_ext(c.fpu.st_regs[i], b); std::fwrite(b, 1, 10, f); }
    std::fclose(f);
  };
  struct Ev { double ms; char kind; int a, b, c; };
  std::vector<Ev> evs;
  if (const char* e = std::getenv("AFU_EVENTS")) {
    std::string s = e;
    size_t p = 0;
    while (p < s.size()) {
      size_t q = s.find(',', p);
      std::string item = s.substr(p, q == std::string::npos ? std::string::npos : q - p);
      p = q == std::string::npos ? s.size() : q + 1;
      Ev ev{};
      char kind[8] = {};
      int n = std::sscanf(item.c_str(), "%lf:%7[a-z]:%i:%i:%i", &ev.ms, kind, &ev.a, &ev.b, &ev.c);
      if (n >= 2) { ev.kind = kind[0]; evs.push_back(ev); }
    }
  }
  // Watchdog (AFU_WATCH=1): every 2 s report the instruction count and position, to find hangs.
  std::atomic<bool> done{false};
  std::thread watch;
  if (std::getenv("AFU_WATCH")) {
    watch = std::thread([&] {
      while (!done) {
        std::this_thread::sleep_for(std::chrono::seconds(2));
        std::fprintf(stderr, "watch: game %.1f ms, %llu instructions, eip %08x ecx %08x\n", m.game_time_ms(),
                     (unsigned long long)m.cpu().instructions, m.cpu().eip, m.cpu().r[afu::machine::ECX]);
      }
    });
  }
  auto t0 = std::chrono::steady_clock::now();
  std::vector<int16_t> sound_so_far;  // drained by "ms:a" events, which report the sound produced
  double last_a = m.game_time_ms();
  for (const Ev& ev : evs) {
    if (ev.ms < m.game_time_ms()) continue;  // event before the loaded state
    while (ev.ms > m.game_time_ms() && !m.finished()) {
      if (std::getenv("AFU_SPRTRACE")) {  // the current away-team person's sprite, whenever it changes
        m.run(std::min(2.0, ev.ms - m.game_time_ms()), ipms);
        static std::string last;
        try {
          auto& mem = m.memory();
          const uint32_t world = mem.read32(0x7ff0000 + 0x2115b8);
          const uint32_t obj = mem.read32(world + 0x10);
          const uint32_t spr = obj ? mem.read32(obj + 0xe8) : 0;
          if (spr) {
            const uint32_t path = mem.read32(spr + 0xb0);
            char b[200];
            std::snprintf(b, sizeof b, "x %d y %d w %d scale %d frame %u flags %02x dirty %02x path %s %d,%d idx %d",
                          int16_t(mem.read16(spr + 0x50)), int16_t(mem.read16(spr + 0x52)), int16_t(mem.read16(spr + 0x54)),
                          int(mem.read32(spr + 0x98)), mem.read32(spr + 0x58), mem.read8(spr + 0x38), mem.read8(spr + 0x14),
                          path ? "on" : "off", path ? int(int16_t(mem.read16(path))) : 0, path ? int(int16_t(mem.read16(path + 2))) : 0,
                          path ? int(mem.read32(path + 8)) : 0);
            if (last != b) {
              last = b;
              std::fprintf(stderr, "spr %u %s\n", mem.read32(m.cpu().watch_address), b);
            }
          }
        } catch (...) {}
      } else
      m.run(std::min(100.0, ev.ms - m.game_time_ms()), ipms);
      shadow.tick();
    }
    if (m.finished()) break;
    if (ev.kind == 'm') m.mouse(ev.a, ev.b, ev.c);
    else if (ev.kind == 'k') m.key(uint8_t(ev.a));
    else if (ev.kind == 's') save(std::string(argv[4]) + "." + std::to_string(int(ev.ms)) + ".ppm");
    else if (ev.kind == 'v') m.save_state(std::string(argv[4]) + "." + std::to_string(int(ev.ms)) + ".state");
    else if (ev.kind == 'a') {
      std::vector<int16_t> part;
      int rate = 22050;
      m.audio(part, rate);
      std::fprintf(stderr, "%9.0f sound: %.0f ms of sound in %.0f ms of game time (rate %d)\n", ev.ms,
                   part.size() / 2 * 1000.0 / rate, ev.ms - last_a, rate);
      last_a = ev.ms;
      sound_so_far.insert(sound_so_far.end(), part.begin(), part.end());
    }
    else if (ev.kind == 'c') {  // "ms:c" with AFU_CALL="func:arg:...": the game calls func(args) (cdecl)
      // Args: hex numbers, o<id> (object with that id that has a sprite), s<id> (its sprite),
      // a<id>/<id>/... (an array of those sprites, written at 0x3100). Waits for the game's idle loop.
      auto& c = m.cpu();
      int want_x = -1, want_y = -1;  // o<id>@x;y: the one standing there (crew objects have no name)
      auto find_object = [&](uint32_t id) -> uint32_t {
        for (uint32_t a = 0x1000000; a + 0x100 < 0x4000000; a += 4) {
          uint32_t v;
          try { v = m.memory().read32(a); } catch (...) { a = (a | 0xfff); continue; }
          if (v != id) continue;
          uint32_t spr = 0;
          try { spr = m.memory().read32(a + 0xe8); } catch (...) { continue; }
          if (spr < 0x1000000 || spr >= 0x4000000) continue;
          std::string name;
          try { for (uint32_t k = 0; k < 24; ++k) { const uint8_t ch = m.memory().read8(a + 0x48 + k); if (!ch) break; name += char(ch); } } catch (...) {}
          if (want_x >= 0) {
            if (int(m.memory().read32(a + 0x10)) != want_x || int(m.memory().read32(a + 0x14)) != want_y) continue;
          } else if (name.size() < 2) continue;
          std::fprintf(stderr, "call: object %x at %x (%s), sprite %x\n", id, a, name.c_str(), spr);
          return a;
        }
        std::fprintf(stderr, "call: object %x not found\n", id);
        return 0;
      };
      if (const char* poke = std::getenv("AFU_POKE")) {  // "addr:hexbytes;..." written first (DS-relative, as the game's pointers)
        std::string ps = poke;
        for (size_t p = 0; p < ps.size();) {
          size_t e = ps.find(';', p);
          std::string one = ps.substr(p, e == std::string::npos ? std::string::npos : e - p);
          p = e == std::string::npos ? ps.size() : e + 1;
          const size_t colon = one.find(':');
          if (colon == std::string::npos) continue;
          uint32_t at = m.cpu().seg[afu::machine::DS].base + uint32_t(std::stoul(one.substr(0, colon), nullptr, 16));
          for (size_t k = colon + 1; k + 1 < one.size(); k += 2) m.memory().write8(at++, uint8_t(std::stoul(one.substr(k, 2), nullptr, 16)));
        }
      }
      std::vector<uint32_t> args;
      // "ms:c:n" (n > 0) takes AFU_CALL<n>, so one run can make several calls.
      const std::string call_var = ev.a > 0 ? "AFU_CALL" + std::to_string(ev.a) : "AFU_CALL";
      std::string spec = std::getenv(call_var.c_str()) ? std::getenv(call_var.c_str()) : "";
      uint32_t func = 0;
      for (size_t p = 0, k = 0; p <= spec.size(); ++k) {
        size_t q = spec.find(':', p);
        std::string t = spec.substr(p, q == std::string::npos ? std::string::npos : q - p);
        p = q == std::string::npos ? spec.size() + 1 : q + 1;
        if (k == 0) { func = uint32_t(std::stoul(t, nullptr, 16)); continue; }
        want_x = want_y = -1;
        if (const size_t at = t.find('@'); at != std::string::npos && t[0] != 'a') {
          std::sscanf(t.c_str() + at + 1, "%d;%d", &want_x, &want_y);
          t = t.substr(0, at);
        }
        if (t[0] == 'o') args.push_back(find_object(uint32_t(std::stoul(t.substr(1), nullptr, 16))));
        else if (t[0] == 's') { const uint32_t o = find_object(uint32_t(std::stoul(t.substr(1), nullptr, 16))); args.push_back(o ? m.memory().read32(o + 0xe8) : 0); }
        else if (t[0] == 'a') {
          uint32_t at = 0x3100, n = 0;
          for (size_t r = 1; r < t.size();) {
            size_t e = t.find('/', r);
            std::string one = t.substr(r, e == std::string::npos ? std::string::npos : e - r);
            want_x = want_y = -1;
            if (const size_t at2 = one.find('@'); at2 != std::string::npos) {
              std::sscanf(one.c_str() + at2 + 1, "%d;%d", &want_x, &want_y);
              one = one.substr(0, at2);
            }
            const uint32_t o = find_object(uint32_t(std::stoul(one, nullptr, 16)));
            m.memory().write32(at + 4 * n++, o ? m.memory().read32(o + 0xe8) : 0);
            r = e == std::string::npos ? t.size() : e + 1;
          }
          args.push_back(at);
        } else args.push_back(uint32_t(std::stoul(t, nullptr, 16)));
      }
      for (int guard = 0; guard < 3000 && !(c.watch_hits >= 8 && (c.eflags & afu::machine::IF)); ++guard) m.run(1, ipms);
      const uint8_t stub[] = {0x83, 0xc4, uint8_t(4 * args.size()), 0x61, 0xcf};  // ADD ESP,n; POPAD; IRETD
      m.memory().write(0x3020, stub, sizeof stub);
      const uint32_t saved[11] = {c.r[afu::machine::EDI], c.r[afu::machine::ESI], c.r[afu::machine::EBP], c.r[afu::machine::ESP],
                                  c.r[afu::machine::EBX], c.r[afu::machine::EDX], c.r[afu::machine::ECX], c.r[afu::machine::EAX],
                                  c.eip, c.seg[afu::machine::CS].selector, c.eflags};
      for (int i = 10; i >= 0; --i) c.push32(saved[i]);
      for (size_t i = args.size(); i-- > 0;) c.push32(args[i]);
      c.push32(0x3020);
      c.eip = func + 0x7ff0000;
      c.watch_hits = 0;
      std::fprintf(stderr, "%9.0f call %x with %zu arguments\n", m.game_time_ms(), func, args.size());
    }
    else if (ev.kind == 'p') {  // "ms:p:address": a dword at a pointer the game holds (DS-relative), safe
      const uint32_t a = m.cpu().seg[afu::machine::DS].base + uint32_t(ev.a);
      try {
        std::fprintf(stderr, "%9.0f ds[%08x] = %u (0x%x) dsbase %x\n", ev.ms, uint32_t(ev.a), m.memory().read32(a), m.memory().read32(a), m.cpu().seg[afu::machine::DS].base);
      } catch (...) {
        std::fprintf(stderr, "%9.0f ds[%08x] unmapped (dsbase %x)\n", ev.ms, uint32_t(ev.a), m.cpu().seg[afu::machine::DS].base);
      }
    }
    else if (ev.kind == 'l') {  // "ms:l:offset": the objects of the world's list at +offset (nodes: object, -, next), id and flags
      const uint32_t ds = 0;  // (pointers the game holds are linear here, as AFU_SPRTRACE reads them)
      try {
        const uint32_t world = m.memory().read32(0x7ff0000 + 0x2115b8);
        uint32_t node = m.memory().read32(ds + world + uint32_t(ev.a));
        std::fprintf(stderr, "%9.0f list +%x:", ev.ms, unsigned(ev.a));
        for (int guard = 0; node && guard < 64; ++guard) {
          const uint32_t obj = m.memory().read32(ds + node);
          std::fprintf(stderr, " %x/flags %02x/screen %d", m.memory().read32(ds + obj), m.memory().read8(ds + obj + 4),
                       int(m.memory().read8(ds + obj + 0x30)));
          node = m.memory().read32(ds + node + 8);
        }
        std::fprintf(stderr, "\n");
      } catch (...) {
        std::fprintf(stderr, "%9.0f list +%x unmapped\n", ev.ms, unsigned(ev.a));
      }
    }
    else if (ev.kind == 'w') {  // "ms:w:address:value": write a dword (DS-relative = linear here)
      try { m.memory().write32(uint32_t(ev.a), uint32_t(ev.b)); } catch (...) { std::fprintf(stderr, "%9.0f w %08x unmapped\n", ev.ms, uint32_t(ev.a)); }
    }
    else if (ev.kind == 'g' || ev.kind == 'h') {
      // Span filler tests (combat). "ms:g": keep the triangle set-up of the next call of the span
      // routine 0xbde24 (descriptor area 0x236e00..0x237200, its rows, [0x16cad0]). "ms:h:kind:bits":
      // at the next main-loop head (0x82915) run 0xbde24 on that set-up with the triangle's kind
      // (d+8 & 0x1f) and bits: 1 fog gradient, 2 shade gradient, 4 translucent, 8 [0x16cad0] = 1;
      // the area is put back after. Shadow FillTriangle to compare the fillers.
      static std::vector<uint8_t> snap, keep;
      static uint32_t snap_rows = 0, snap_detail = 0, keep_detail = 0;
      static bool want_snap = false, probes = false, restore = false;
      static uint32_t snap_min = 0;
      static int pend_kind = -1, pend_bits = 0;
      const uint32_t S = 0x7ff0000, lo = 0x236e00 + S, n = 0x400;
      auto& mm = m;
      if (!probes) {
        probes = true;
        m.cpu().add_probe(0xbde24 + S, [&mm, lo, n](afu::machine::Cpu& c) {
          if (!want_snap) return;
          if (mm.memory().read32(c.r[afu::machine::ESP] + 4) < snap_min) return;
          want_snap = false;
          snap.resize(n);
          for (uint32_t k = 0; k < n; ++k) snap[k] = mm.memory().read8(lo + k);
          snap_rows = mm.memory().read32(c.r[afu::machine::ESP] + 4);
          snap_detail = mm.memory().read32(0x16cad0 + 0x7ff0000);
          std::fprintf(stderr, "%9.0f filler set-up kept: rows %u, kind %u\n", mm.game_time_ms(), snap_rows,
                       mm.memory().read8(mm.memory().read32(0x236f50 + 0x7ff0000) + 8) & 0x1fu);
        });
        m.cpu().add_probe(0x82915 + S, [&mm, lo, n](afu::machine::Cpu& c) {
          if (pend_kind < 0 || snap.empty()) return;
          keep.resize(n);
          for (uint32_t k = 0; k < n; ++k) keep[k] = mm.memory().read8(lo + k);
          keep_detail = mm.memory().read32(0x16cad0 + 0x7ff0000);
          for (uint32_t k = 0; k < n; ++k) mm.memory().write8(lo + k, snap[k]);
          const uint32_t d = mm.memory().read32(0x236f50 + 0x7ff0000);
          const uint8_t k8 = mm.memory().read8(d + 8);
          mm.memory().write8(d + 8, uint8_t((k8 & 0xc0) | (pend_bits & 4 ? 0x20 : 0) | (pend_kind & 0x1f)));
          auto grad = [&](uint32_t a, uint32_t b, bool on) {
            if (!on) { mm.memory().write32(d + a, 0); mm.memory().write32(d + b, 0); }
            else if (mm.memory().read32(d + a) == 0 && mm.memory().read32(d + b) == 0) mm.memory().write32(d + b, 0x100);
          };
          grad(0x80, 0x84, pend_bits & 1);
          grad(0x58, 0x5c, pend_bits & 2);
          // Fog / shade row tables (as the set-up's level() leaves them) where the kept triangle had none.
          if (mm.memory().read32(d + 0x88) == 0) {
            mm.memory().write32(d + 0x88, 0x23c784 + 0x7ff0000 + 0x1000);
            mm.memory().write32(d + 0x8c, 0x23c784 + 0x7ff0000 + 0x1000);
            mm.memory().write32(d + 0x68, 0x80000000u);
            mm.memory().write32(d + 0x6c, 0x80000000u);
          }
          if (mm.memory().read32(d + 0x60) == 0) {
            mm.memory().write32(d + 0x60, 0x24e384 + 0x7ff0000 + 0x1000);
            mm.memory().write32(d + 0x64, 0x24e384 + 0x7ff0000 + 0x1000);
            mm.memory().write32(d + 0x40, 0x80000000u);
            mm.memory().write32(d + 0x44, 0x80000000u);
          }
          // Untextured kinds take a colour index at d+4.
          const int kd = pend_kind & 0x1f;
          if (kd == 3 || kd == 4 || kd == 7 || kd == 0) mm.memory().write32(d + 4, 0x30);
          mm.memory().write32(0x16cad0 + 0x7ff0000, (pend_bits & 8) ? 1 : (snap_detail == 1 ? 2 : snap_detail));
          std::fprintf(stderr, "%9.0f filler test: kind %d bits %d\n", mm.game_time_ms(), pend_kind, pend_bits);
          pend_kind = -1;
          const uint32_t routine = (pend_bits & 16) ? 0xbe0ac : 0xbde24;  // 16: the two-pass (no depth) spans
          const uint8_t stub[] = {0x83, 0xc4, 4, 0x61, 0xcf};  // ADD ESP,4; POPAD; IRETD
          mm.memory().write(0x3040, stub, sizeof stub);
          const uint32_t saved[11] = {c.r[afu::machine::EDI], c.r[afu::machine::ESI], c.r[afu::machine::EBP], c.r[afu::machine::ESP],
                                      c.r[afu::machine::EBX], c.r[afu::machine::EDX], c.r[afu::machine::ECX], c.r[afu::machine::EAX],
                                      c.eip, c.seg[afu::machine::CS].selector, c.eflags};
          for (int i = 10; i >= 0; --i) c.push32(saved[i]);
          c.push32(snap_rows);
          c.push32(0x3040);
          // Through a JMP so the routine's entry probes (the shadow's) see the call.
          const uint32_t target = routine + 0x7ff0000, rel = target - (0x3050 + 5);
          const uint8_t jmp[] = {0xe9, uint8_t(rel), uint8_t(rel >> 8), uint8_t(rel >> 16), uint8_t(rel >> 24)};
          mm.memory().write(0x3050, jmp, sizeof jmp);
          c.eip = 0x3050;
          restore = true;
        });
        m.cpu().add_probe(0x3040, [&mm, lo, n](afu::machine::Cpu&) {
          if (!restore) return;
          restore = false;
          for (uint32_t k = 0; k < n; ++k) mm.memory().write8(lo + k, keep[k]);
          mm.memory().write32(0x16cad0 + 0x7ff0000, keep_detail);
        });
      }
      if (ev.kind == 'g') { want_snap = true; snap_min = uint32_t(ev.a); }
      else { pend_kind = ev.a; pend_bits = ev.b; }
    }
    else if (ev.kind == 'o') {  // "ms:o:i": poke i of AFU_POKE="base,off,off...,last=value;..." (original
      // addresses): from [base] follow the dword pointers at each offset but the last, write value there
      std::string list = std::getenv("AFU_POKE") ? std::getenv("AFU_POKE") : "";
      for (int k = 0; k < ev.a && list.find(';') != std::string::npos; ++k) list = list.substr(list.find(';') + 1);
      list = list.substr(0, list.find(';'));
      const size_t eq = list.find('=');
      if (eq != std::string::npos) {
        std::vector<uint32_t> path;
        for (size_t q = 0; q < eq;) {
          size_t c = list.find(',', q);
          if (c == std::string::npos || c > eq) c = eq;
          path.push_back(uint32_t(std::stoul(list.substr(q, c - q), nullptr, 0)));
          q = c + 1;
        }
        uint32_t at = path[0] + 0x7ff0000;
        for (size_t k = 1; k < path.size(); ++k) at = m.memory().read32(at) + path[k];
        std::string val = list.substr(eq + 1);
        if (!val.empty() && val.back() == 'b') m.memory().write8(at, uint8_t(std::stoul(val.substr(0, val.size() - 1), nullptr, 0)));  // "…=0x10b": a byte
        else m.memory().write32(at, uint32_t(std::stoul(val, nullptr, 0)));
        std::fprintf(stderr, "%9.0f poke %08x = %s\n", ev.ms, at, list.substr(eq + 1).c_str());
      }
    }
    else if (ev.kind == 't') {  // "ms:t:address:delta": [address] = game clock + delta (original addresses)
      m.memory().write32(uint32_t(ev.a) + 0x7ff0000, m.memory().read32(0x159554 + 0x7ff0000) + uint32_t(ev.b));
    }
    else if (ev.kind == 'r') {  // "ms:r:address": print a dword of the game's memory (original address)
      const uint32_t a = uint32_t(ev.a) + 0x7ff0000;
      std::fprintf(stderr, "%9.0f [%08x] = %u\n", ev.ms, uint32_t(ev.a), m.memory().read32(a));
    }
    else if (ev.kind == 'b') {  // "ms:b": likely return addresses on the stack (original addresses)
      auto& c = m.cpu();
      std::fprintf(stderr, "%9.0f stack eip=%x:", ev.ms, c.eip - 0x7ff0000);
      const uint32_t sp = c.seg[afu::machine::SS].base + c.r[afu::machine::ESP];
      for (uint32_t k = 0; k < 400; ++k) {
        uint32_t v = 0;
        try { v = m.memory().read32(sp + k * 4); } catch (...) { break; }
        if (v >= 0x8000000 && v < 0x80e0000) std::fprintf(stderr, " %x", v - 0x7ff0000);
      }
      std::fprintf(stderr, "\n");
    }
    else if (ev.kind == 'd') {  // "ms:d:address:length": raw bytes of game memory (original address) to <out>.<address>.bin
      std::vector<uint8_t> buf(size_t(ev.b));
      m.memory().read(uint32_t(ev.a) + 0x7ff0000, buf.data(), buf.size());
      char name[64];
      std::snprintf(name, sizeof name, ".%x.bin", uint32_t(ev.a));
      std::FILE* f = std::fopen((std::string(argv[4]) + name).c_str(), "wb");
      std::fwrite(buf.data(), 1, buf.size(), f);
      std::fclose(f);
    }
    else if (ev.kind == 'g' && r3d_scale > 0) {
      const uint32_t base = m.memory().read32(0x150350 + 0x7ff0000);  // back buffer row 0
      std::vector<uint8_t> back(640 * 480);
      m.memory().read(base, back.data(), back.size());
      auto write = [&](const std::string& name, const std::vector<uint8_t>& img, int w, int h) {
        std::FILE* f = std::fopen(name.c_str(), "wb");
        std::fprintf(f, "P6\n%d %d\n255\n", w, h);
        for (uint8_t i : img) {
          auto c = m.palette()[i];
          uint8_t rgb[3] = {uint8_t((c[0] & 63) * 4), uint8_t((c[1] & 63) * 4), uint8_t((c[2] & 63) * 4)};
          std::fwrite(rgb, 1, 3, f);
        }
        std::fclose(f);
      };
      const std::string stem = std::string(argv[4]) + "." + std::to_string(int(ev.ms));
      if (!scene.last_frame().shown.empty()) back = scene.last_frame().shown;  // as it was shown
      if (std::getenv("AFU_ZDUMP")) {  // depth buffer scale against the polygons' 1/z
        const uint32_t zb = m.memory().read32(0x236f0c + 0x7ff0000), pitch = m.memory().read32(0x211ed4 + 0x7ff0000);
        uint32_t zmin = ~0u, zmax = 0; int32_t vmin = INT32_MAX, vmax = INT32_MIN;
        for (uint32_t i = 0; i < pitch * 240; ++i) { uint32_t z = m.memory().read32(zb + i * 4); if (z) { zmin = std::min(zmin, z); zmax = std::max(zmax, z); } }
        for (auto& p : scene.last_frame().polygons) for (auto& v : p.v) { vmin = std::min(vmin, v.z); vmax = std::max(vmax, v.z); }
        std::fprintf(stderr, "zbuf %x..%x  vertices %x..%x pitch %u  row step %d, offset %d\n", zmin, zmax, vmin, vmax, pitch,
                     int(m.memory().read32(0x211f14 + 0x7ff0000)), int(m.memory().read32(0x211ed8 + 0x7ff0000)));
        for (int y = 60; y <= 130; y += 10) {
          std::fprintf(stderr, "row %d flag %d:", y, m.memory().read8(0x236a14 + 0x7ff0000 + y));
          for (int x = 110; x <= 220; x += 10) std::fprintf(stderr, " %x", m.memory().read32(zb + (y * pitch + x) * 4));
          std::fprintf(stderr, "\n");
        }
      }
      write(stem + ".orig.ppm", back, 640, 480);
      std::vector<uint8_t> one = scene.last_frame().snapshots.empty() ? back : scene.last_frame().snapshots.back();  // before the 3D
      scene.render(scene.last_frame(), 1, one, 640, 480, base, 640);
      size_t diff = 0;
      for (size_t i = 0; i < one.size(); ++i) diff += one[i] != back[i];
      write(stem + ".r1.ppm", one, 640, 480);
      const int s = r3d_scale, W = 640 * s, H = 480 * s;
      std::vector<uint8_t> big(size_t(W) * H);
      for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) big[size_t(y) * W + x] = back[size_t(y / s) * 640 + size_t(x / s)];
      scene.render(scene.last_frame(), s, big, W, H, base, 640);
      write(stem + ".r" + std::to_string(s) + ".ppm", big, W, H);
      {  // as the window would show it: enlarged screen with the native 3D over it (beams kept in front)
        uint32_t pal[256];
        for (int i = 0; i < 256; ++i) {
          auto c = m.palette()[size_t(i)];
          pal[i] = 0xff000000u | uint32_t((c[0] & 63) * 4) << 16 | uint32_t((c[1] & 63) * 4) << 8 | uint32_t((c[2] & 63) * 4);
        }
        std::vector<uint32_t> rgb(size_t(W) * H);
        for (int y = 0; y < H; ++y)
          for (int x = 0; x < W; ++x) rgb[size_t(y) * W + x] = pal[back[size_t(y / s) * 640 + size_t(x / s)]];
        std::vector<uint32_t> vga_rgb;
        std::vector<uint8_t> vga;
        int vw = 0, vh = 0;
        m.frame(vga_rgb, vw, vh, &vga, nullptr);  // what the window would show under the layer
        if (vga.size() == 640 * 480)
          for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) rgb[size_t(y) * W + x] = pal[vga[size_t(y / s) * 640 + size_t(x / s)]];
        scene.render_rgb(scene.last_frame(), s, rgb, W, H, vga.size() == 640 * 480 ? vga.data() : nullptr, pal);
        {  // the same frame for the OpenGL drawing (afu-gl-test): <stem>.gpu and <stem>.screen
          afu::dos::GpuFrame g;
          if (vga.size() == 640 * 480 && scene.build_gpu(scene.last_frame(), vga.data(), g)) {
            g.save(stem + ".gpu");
            std::FILE* f = std::fopen((stem + ".screen").c_str(), "wb");
            std::fwrite(vga.data(), 1, vga.size(), f);
            std::fwrite(pal, 4, 256, f);
            std::fclose(f);
          }
        }
        std::vector<uint32_t> layer;
        int rect[4] = {};
        const auto t0 = std::chrono::steady_clock::now();
        for (int k = 0; k < 10; ++k) scene.render_layer(scene.last_frame(), s, vga.data(), pal, layer, rect);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 10;
        std::fprintf(stderr, "layer %dx%d at %d,%d (x%d): %.2f ms\n", rect[2], rect[3], rect[0], rect[1], s, ms);
        std::FILE* f = std::fopen((stem + ".c" + std::to_string(s) + ".ppm").c_str(), "wb");
        std::fprintf(f, "P6\n%d %d\n255\n", W, H);
        for (uint32_t c : rgb) { uint8_t b[3] = {uint8_t(c >> 16), uint8_t(c >> 8), uint8_t(c)}; std::fwrite(b, 1, 3, f); }
        std::fclose(f);
      }
      std::fprintf(stderr, "%9.0f 3d: %zu polygons in the last frame, %zu pixels differ at 1x, %llu captured\n", ev.ms,
                   scene.last_frame().polygons.size(), diff, (unsigned long long)scene.captured());
    }
    else if (ev.kind == 'u') {  // "ms:u": the game's sound list (lib\\sounds.cpp) and the sound card
      auto& mem = m.memory();
      const uint32_t S = 0x7ff0000;
      std::fprintf(stderr, "%9.0f sounds: on=%d, %s\n%s", ev.ms, mem.read8(S + 0x189558), m.describe_sound().c_str(),
                   m.describe_game_sounds().c_str());
      uint32_t node = mem.read32(S + 0x18ee78);
      for (int n = 0; node && n < 64; ++n) {
        const uint32_t obj = mem.read32(node);
        char name[16] = {};
        for (int k = 0; k < 15; ++k) name[k] = char(mem.read8(obj + 0x78 + uint32_t(k)));
        const uint32_t idx = mem.read32(obj);
        std::fprintf(stderr, "          %-14s state %u, slot %d, handle %x\n", name, mem.read8(obj + 0x5c), int32_t(idx),
                     idx < 0x1000 ? mem.read32(S + 0x20ef14 + 4 * idx) : 0xffffffffu);
        node = mem.read32(node + 8);
      }
    }
    else if (ev.kind == 'p') {  // "ms:p": the palette (256 x 3 bytes as the DAC holds them) to <out>.pal
      std::FILE* f = std::fopen((std::string(argv[4]) + ".pal").c_str(), "wb");
      for (const auto& c : m.palette()) std::fwrite(c.data(), 1, 3, f);
      std::fclose(f);
    }
    else if (ev.kind == 'f') {  // "ms:f": colour indices used in the picture above the panel, with their palette
      std::vector<uint8_t> px(640 * 380);
      m.memory().read(0x4200000, px.data(), px.size());
      int count[256] = {};
      for (uint8_t v : px) ++count[v];
      std::fprintf(stderr, "%9.0f picture:", ev.ms);
      for (int k = 0; k < 256; ++k)
        if (count[k] > 200) {
          auto p = m.palette()[k];
          std::fprintf(stderr, " %d:%d(%d,%d,%d)", k, count[k], p[0], p[1], p[2]);
        }
      std::fprintf(stderr, "\n");
    }
    else if (ev.kind == 'n') snapshot(std::string(argv[4]) + "." + std::to_string(int(ev.ms)) + ".snap");
  }
  // Profile (AFU_PROFILE=out.txt): after the events, run 1 ms at a time and record where the
  // processor is at the end of each millisecond (code selector and offset).
  if (const char* prof = std::getenv("AFU_PROFILE")) {
    std::FILE* pf = std::fopen(prof, "w");
    while (!m.finished() && m.game_time_ms() < seconds * 1000) {
      m.run(1.0, ipms);
      std::fprintf(pf, "%04x %08x\n", m.cpu().seg[afu::machine::CS].selector, m.cpu().eip);
    }
    std::fclose(pf);
  }
  while (!m.finished() && seconds * 1000 > m.game_time_ms()) {
    m.run(std::min(100.0, seconds * 1000 - m.game_time_ms()), ipms);
    shadow.tick();
  }
  double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  std::printf("game time %.1f s, wall time %.1f s, %.1f M instructions/s, %s\n", seconds, wall,
              double(m.cpu().instructions) / wall / 1e6, m.finished() ? m.stop_reason().c_str() : "still running");
  std::printf("sound card interrupts taken back before delivery: %llu\n", (unsigned long long)m.sb_irqs_dropped());
  std::printf("%s", shadow.report().c_str());
  std::printf("timer divisor %u (%.1f Hz), %llu timer interrupts delivered\n", m.timer_divisor(),
              1193182.0 / m.timer_divisor(), (unsigned long long)m.timer_ticks());
  save(argv[4]);
  // Sound (AFU_WAV=file): everything the game played, as a WAV file at the last rate used.
  if (const char* wav = std::getenv("AFU_WAV")) {
    std::vector<int16_t> s = sound_so_far;
    int rate = 22050;
    m.audio(s, rate);
    std::FILE* f = std::fopen(wav, "wb");
    uint32_t data = uint32_t(s.size() * 2), riff = 36 + data, fmt = 16, byte_rate = uint32_t(rate) * 4;
    uint16_t pcm = 1, ch = 2, align = 4, bits = 16;
    uint32_t r = uint32_t(rate);
    std::fwrite("RIFF", 1, 4, f); std::fwrite(&riff, 4, 1, f); std::fwrite("WAVEfmt ", 1, 8, f);
    std::fwrite(&fmt, 4, 1, f); std::fwrite(&pcm, 2, 1, f); std::fwrite(&ch, 2, 1, f); std::fwrite(&r, 4, 1, f);
    std::fwrite(&byte_rate, 4, 1, f); std::fwrite(&align, 2, 1, f); std::fwrite(&bits, 2, 1, f);
    std::fwrite("data", 1, 4, f); std::fwrite(&data, 4, 1, f); std::fwrite(s.data(), 2, s.size(), f);
    std::fclose(f);
    std::printf("sound: %zu samples at %d Hz\n", s.size() / 2, rate);
  }
  done = true;
  if (watch.joinable()) watch.join();
  return 0;
}
