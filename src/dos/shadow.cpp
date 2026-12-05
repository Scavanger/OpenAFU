// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/dos/shadow.h"

#include <cstdio>
#include <cstring>
#include <memory>
#include <unordered_map>

namespace afu::dos {

namespace {

using machine::Cpu;
using machine::Memory;

// The game's memory directly (replace mode).
class RealGuest : public Guest {
 public:
  explicit RealGuest(Memory& m) : m_(m) {}
  uint8_t r8(uint32_t a) override { return m_.read8(a); }
  void w8(uint32_t a, uint8_t v) override { m_.write8(a, v); }

 private:
  Memory& m_;
};

// Replace mode: reads come from the game's memory; the first write to a page copies it, later
// accesses to that page use the copy. commit() puts the written pages into the game. Fast, so a
// native called hundreds of times a second costs little.
class PageScratch : public Guest {
 public:
  explicit PageScratch(Memory& m) : m_(m) {}
  uint8_t r8(uint32_t a) override {
    if (uint8_t* p = copy(a >> Memory::kPageBits)) return p[a & kMask];
    return m_.read8(a);
  }
  void w8(uint32_t a, uint8_t v) override { make(a >> Memory::kPageBits)[a & kMask] = v; }
  uint16_t r16(uint32_t a) override {
    if ((a & kMask) > kMask - 1) return Guest::r16(a);
    if (uint8_t* p = copy(a >> Memory::kPageBits)) { uint16_t v; std::memcpy(&v, p + (a & kMask), 2); return v; }
    return m_.read16(a);
  }
  uint32_t r32(uint32_t a) override {
    if ((a & kMask) > kMask - 3) return Guest::r32(a);
    if (uint8_t* p = copy(a >> Memory::kPageBits)) { uint32_t v; std::memcpy(&v, p + (a & kMask), 4); return v; }
    return m_.read32(a);
  }
  void w16(uint32_t a, uint16_t v) override {
    if ((a & kMask) > kMask - 1) { Guest::w16(a, v); return; }
    std::memcpy(make(a >> Memory::kPageBits) + (a & kMask), &v, 2);
  }
  void w32(uint32_t a, uint32_t v) override {
    if ((a & kMask) > kMask - 3) { Guest::w32(a, v); return; }
    std::memcpy(make(a >> Memory::kPageBits) + (a & kMask), &v, 4);
  }
  void commit() {
    for (const auto& [page, buf] : pages_) m_.write(page << Memory::kPageBits, buf.get(), Memory::kPageSize);
  }

 private:
  static constexpr uint32_t kMask = Memory::kPageSize - 1;
  uint8_t* copy(uint32_t page) {
    if (page == last_page_) return last_buf_;
    auto it = pages_.find(page);
    if (it == pages_.end()) return nullptr;
    last_page_ = page;
    last_buf_ = it->second.get();
    return last_buf_;
  }
  uint8_t* make(uint32_t page) {
    if (uint8_t* p = copy(page)) return p;
    auto buf = std::make_unique<uint8_t[]>(Memory::kPageSize);
    m_.read(page << Memory::kPageBits, buf.get(), Memory::kPageSize);  // throws PageFault if unmapped
    uint8_t* p = buf.get();
    pages_.emplace(page, std::move(buf));
    last_page_ = page;
    last_buf_ = p;
    return p;
  }
  Memory& m_;
  std::unordered_map<uint32_t, std::unique_ptr<uint8_t[]>> pages_;
  uint32_t last_page_ = ~0u;
  uint8_t* last_buf_ = nullptr;
};

// Memory as it was at the call (shadow mode): pages the original changed are read from their
// saved copies; writes go to a scratch area.
// Puts a native's result where the caller expects it.
void set_result(Cpu& c, Signature::Returns kind, uint64_t result) {
  uint32_t& eax = c.r[machine::EAX];
  switch (kind) {
    case Signature::Returns::Nothing: break;
    case Signature::Returns::Eax: eax = uint32_t(result); break;
    case Signature::Returns::EdxEax: eax = uint32_t(result); c.r[machine::EDX] = uint32_t(result >> 32); break;
    case Signature::Returns::Al: eax = (eax & ~0xffu) | (uint32_t(result) & 0xff); break;
    case Signature::Returns::Ax: eax = (eax & ~0xffffu) | (uint32_t(result) & 0xffff); break;
  }
}

class ScratchGuest : public Guest {
 public:
  ScratchGuest(Memory& m, const Memory::Journal& before) : m_(m), before_(before) {}
  uint8_t r8(uint32_t a) override {
    if (auto w = writes.find(a); w != writes.end()) return w->second;
    return original(a);
  }
  void w8(uint32_t a, uint8_t v) override { writes[a] = v; }
  uint8_t original(uint32_t a) const {
    if (auto p = before_.find(a >> Memory::kPageBits); p != before_.end()) return p->second[a & (Memory::kPageSize - 1)];
    return m_.read8(a);
  }
  std::unordered_map<uint32_t, uint8_t> writes;

 private:
  Memory& m_;
  const Memory::Journal& before_;
};

const char* mode_name(Shadow::Mode m) {
  return m == Shadow::Mode::Replace ? "replace" : m == Shadow::Mode::Shadow ? "shadow" : "off";
}

}  // namespace

Shadow::Shadow(DosMachine& machine) : m_(machine) {
  m_.cpu().on_hardware_interrupt = [this](bool entering) { on_interrupt(entering); };
}

Shadow::~Shadow() {
  m_.cpu().on_hardware_interrupt = nullptr;
  if (irq_depth_) m_.memory().stop_journal2();
}

void Shadow::on_interrupt(bool entering) {
  if (!active_) return;
  Memory& mem = m_.memory();
  if (entering) {
    if (irq_depth_++ == 0) {
      irq_outside_start_ = m_.outside_events();
      irq_journal_.clear();
      mem.start_journal2(&irq_journal_);
    }
    return;
  }
  if (irq_depth_ == 0 || --irq_depth_ != 0) return;
  mem.stop_journal2();
  irq_outside_ += m_.outside_events() - irq_outside_start_;
  for (const auto& [page, before] : irq_journal_) {
    const uint32_t base = page << Memory::kPageBits;
    for (uint32_t k = 0; k < Memory::kPageSize; ++k)
      if (mem.read8(base + k) != before[k]) irq_written_.insert(base + k);
  }
  irq_journal_.clear();
}

void Shadow::add(uint32_t original, std::string name, Signature sig, NativeFn fn, Mode mode) {
  Entry& e = entries_[original];
  e.name = std::move(name);
  e.sig = sig;
  e.fn = std::move(fn);
  e.mode = mode;
  if (mode == Mode::Off) return;
  m_.cpu().add_probe(original + DosMachine::kProgramShift, [this, original](Cpu&) { on_entry(original); });
  for (const auto& callee : entries_[original].sig.callees) {
    if (!callee_probes_.insert(callee.address).second) continue;
    const uint32_t address = callee.address;
    m_.cpu().add_probe(address + DosMachine::kProgramShift, [this, address](Cpu&) { on_callee_entry(address); });
  }
}

// A declared callee of the function being compared is called (directly from it or deeper):
// record its arguments, return value and the bytes it changes, for playing back to the native.
void Shadow::on_callee_entry(uint32_t address) {
  if (!active_ || in_callee_ || irq_depth_) return;
  const Entry& e = entries_[active_fn_];
  int args = -1;
  for (const auto& c : e.sig.callees)
    if (c.address == address) args = c.args;
  if (args < 0) return;
  Cpu& c = m_.cpu();
  CalleeCall call;
  call.address = address;
  const uint32_t esp = c.r[machine::ESP];
  for (int i = 0; i < args; ++i) call.args.push_back(m_.memory().read32(esp + 4 + 4 * uint32_t(i)));
  callee_calls_.push_back(std::move(call));
  in_callee_ = true;
  callee_outside_start_ = m_.outside_events();
  callee_irq_outside_start_ = irq_outside_;
  callee_journal_.clear();
  m_.memory().start_journal3(&callee_journal_);
  callee_watch_ = c.watch_return(m_.memory().read32(esp), esp + 4, [this](Cpu&) { on_callee_return(); });
}

void Shadow::on_callee_return() {
  Memory& mem = m_.memory();
  mem.stop_journal3();
  in_callee_ = false;
  callee_watch_ = 0;
  callee_outside_ += (m_.outside_events() - callee_outside_start_) - (irq_outside_ - callee_irq_outside_start_);
  CalleeCall& call = callee_calls_.back();
  call.eax = m_.cpu().r[machine::EAX];
  for (const auto& [page, before] : callee_journal_) {
    const uint32_t base = page << Memory::kPageBits;
    for (uint32_t k = 0; k < Memory::kPageSize; ++k)
      if (const uint8_t now = mem.read8(base + k); now != before[k]) call.writes.emplace_back(base + k, now);
  }
  callee_journal_.clear();
}

void Shadow::on_entry(uint32_t original) {
  Entry& e = entries_[original];
  Cpu& c = m_.cpu();
  ++e.stats.calls;
  if (e.mode == Mode::Replace) {
    // On a copy of the pages it writes; the writes reach the game only if the native code finished.
    PageScratch g(m_.memory());
    NativeCall call{g, c.r[machine::ESP], c.r[machine::EAX], c.r[machine::EDX], c.r[machine::EBX], c.r[machine::ECX],
                    DosMachine::kProgramShift};
    call.esi = c.r[machine::ESI];
    call.edi = c.r[machine::EDI];
    call.ebp = c.r[machine::EBP];
    call.replacing = true;
    call.guest_call = [](uint32_t, const std::vector<uint32_t>&) -> uint32_t { throw NotHandled{"needs an original function"}; };
    uint64_t result = 0;
    try {
      result = e.fn(call);
    } catch (const NotHandled&) {
      ++e.stats.not_handled;  // the original runs this time
      return;
    } catch (const machine::PageFault&) {
      ++e.stats.not_handled;
      return;
    }
    g.commit();
    if (call.resume) {  // the original continues from the middle of the function
      call.resume(c);
      ++e.stats.replaced;
      return;
    }
    set_result(c, e.sig.returns, result);
    c.eip = c.pop32();  // back to the caller
    if (e.sig.callee_pops) c.r[machine::ESP] += 4 * uint32_t(e.sig.stack_args);
    ++e.stats.replaced;
    return;
  }
  if (active_) {  // inside another call being compared: compared only on its own
    ++e.stats.nested;
    return;
  }
  active_ = true;
  active_fn_ = original;
  entry_esp_ = c.r[machine::ESP];
  entry_regs_[0] = c.r[machine::EAX];
  entry_regs_[1] = c.r[machine::EDX];
  entry_regs_[2] = c.r[machine::EBX];
  entry_regs_[3] = c.r[machine::ECX];
  entry_regs_[4] = c.r[machine::ESI];
  entry_regs_[5] = c.r[machine::EDI];
  entry_regs_[6] = c.r[machine::EBP];
  entry_outside_ = m_.outside_events();
  entry_ms_ = m_.game_time_ms();
  journal_.clear();
  irq_depth_ = 0;
  irq_outside_ = 0;
  irq_written_.clear();
  callee_calls_.clear();
  in_callee_ = false;
  callee_outside_ = 0;
  m_.memory().start_journal(&journal_);
  const uint32_t ret = m_.memory().read32(entry_esp_);
  const uint32_t after = entry_esp_ + 4 + (e.sig.callee_pops ? 4 * uint32_t(e.sig.stack_args) : 0);
  return_watch_ = c.watch_return(ret, after, [this, original](Cpu&) { on_return(original); });
}

void Shadow::on_return(uint32_t original) {
  Memory& mem = m_.memory();
  mem.stop_journal();
  return_watch_ = 0;
  const bool in_handler = irq_depth_ != 0 || in_callee_;  // returned while a handler or callee runs: not compared
  if (irq_depth_) { mem.stop_journal2(); irq_depth_ = 0; }
  if (in_callee_) { mem.stop_journal3(); m_.cpu().clear_return_watch(callee_watch_); in_callee_ = false; }
  active_ = false;
  Entry& e = entries_[original];
  if (in_handler || m_.outside_events() - irq_outside_ - callee_outside_ != entry_outside_) {
    ++e.stats.outside;
    return;
  }
  ScratchGuest g(mem, journal_);
  NativeCall call{g, entry_esp_, entry_regs_[0], entry_regs_[1], entry_regs_[2], entry_regs_[3], DosMachine::kProgramShift};
  call.esi = entry_regs_[4];
  call.edi = entry_regs_[5];
  call.ebp = entry_regs_[6];
  struct CallMismatch { std::string what; };
  size_t next_call = 0;
  call.guest_call = [&](uint32_t fn, const std::vector<uint32_t>& args) -> uint32_t {
    char b[200];
    if (next_call >= callee_calls_.size()) {
      std::snprintf(b, sizeof b, "native called %x, the original made no more calls", fn);
      throw CallMismatch{b};
    }
    const CalleeCall& rec = callee_calls_[next_call++];
    if (rec.address != fn || rec.args != args) {
      std::string got, want;
      for (uint32_t a : args) { std::snprintf(b, sizeof b, " %x", a); got += b; }
      for (uint32_t a : rec.args) { std::snprintf(b, sizeof b, " %x", a); want += b; }
      std::snprintf(b, sizeof b, "call %zu: native called %x(", next_call, fn);
      throw CallMismatch{b + got + std::string(" ), the original ") + [&] { char t[16]; std::snprintf(t, sizeof t, "%x(", rec.address); return std::string(t); }() + want + " )"};
    }
    for (const auto& [a, v] : rec.writes) g.w8(a, v);
    return rec.eax;
  };
  uint64_t result = 0;
  std::string call_problem;
  try {
    result = e.fn(call);
    if (next_call < callee_calls_.size())
      call_problem = "the original made " + std::to_string(callee_calls_.size() - next_call) + " more calls";
  } catch (const NotHandled&) {
    ++e.stats.not_handled;
    return;
  } catch (const machine::PageFault&) {
    ++e.stats.different;  // the native code read memory that is not there
    return;
  } catch (const CallMismatch& m) {
    call_problem = m.what;
  }
  if (!call_problem.empty()) {
    ++e.stats.different;
    if (log_ && e.logged < 5) { ++e.logged; log_("native " + e.name + " differs from the original: " + call_problem); }
    return;
  }
  // Not compared: the function's own stack frame (below the return address) and its argument slots,
  // which belong to it during the call.
  const uint32_t frame_low = entry_esp_ >= 0x10000 ? entry_esp_ - 0x10000 : 0;
  const uint32_t frame_high = entry_esp_ + 4 + 4 * uint32_t(e.sig.stack_args);
  std::map<uint32_t, uint8_t> changed;
  for (const auto& [page, before] : journal_) {
    const uint32_t base = page << Memory::kPageBits;
    for (uint32_t k = 0; k < Memory::kPageSize; ++k) {
      const uint32_t a = base + k;
      if (a >= frame_low && a < frame_high) continue;
      if (irq_written_.count(a)) continue;  // written by an interrupt handler during the call
      const uint8_t now = mem.read8(a);
      if (now != before[k]) changed[a] = now;
    }
  }
  std::vector<std::string> diffs;
  char b[160];
  const uint32_t eax = m_.cpu().r[machine::EAX], edx = m_.cpu().r[machine::EDX];
  const uint32_t kept = e.sig.returns == Signature::Returns::Al ? 0xff : e.sig.returns == Signature::Returns::Ax ? 0xffff : ~0u;
  if (e.sig.returns != Signature::Returns::Nothing && (uint32_t(result) & kept) != (eax & kept)) {
    std::snprintf(b, sizeof b, "returned %x, the original %x", uint32_t(result), eax);
    diffs.push_back(b);
  }
  if (e.sig.returns == Signature::Returns::EdxEax && uint32_t(result >> 32) != edx) {
    std::snprintf(b, sizeof b, "returned edx %x, the original %x", uint32_t(result >> 32), edx);
    diffs.push_back(b);
  }
  for (const auto& [a, v] : changed) {
    auto w = g.writes.find(a);
    if (w == g.writes.end()) {
      std::snprintf(b, sizeof b, "%08x: original wrote %02x, native did not write", a - DosMachine::kProgramShift, v);
      diffs.push_back(b);
    } else if (w->second != v) {
      std::snprintf(b, sizeof b, "%08x: original wrote %02x, native %02x", a - DosMachine::kProgramShift, v, w->second);
      diffs.push_back(b);
    }
  }
  for (const auto& [a, v] : g.writes) {
    if (a >= frame_low && a < frame_high) continue;
    if (changed.count(a) || irq_written_.count(a)) continue;
    uint8_t was = 0;
    try {
      was = g.original(a);
    } catch (const machine::PageFault&) {  // the native code wrote where the game has no memory
      std::snprintf(b, sizeof b, "%08x: native wrote %02x outside the game's memory", a - DosMachine::kProgramShift, v);
      diffs.push_back(b);
      continue;
    }
    if (v != was) {
      std::snprintf(b, sizeof b, "%08x: native wrote %02x, original left %02x", a - DosMachine::kProgramShift, v, was);
      diffs.push_back(b);
    }
  }
  if (diffs.empty()) {
    ++e.stats.same;
    return;
  }
  ++e.stats.different;
  if (log_ && e.logged < 5) {
    ++e.logged;
    std::string line = "native " + e.name + " differs from the original (args";
    for (int i = 0; i < 4; ++i) {
      std::snprintf(b, sizeof b, " %x", call.arg(i));
      line += b;
    }
    line += "): ";
    for (size_t i = 0; i < diffs.size() && i < 6; ++i) line += (i ? "; " : "") + diffs[i];
    if (diffs.size() > 6) line += "; ... (" + std::to_string(diffs.size()) + " differences)";
    log_(line);
  }
}

void Shadow::tick() {
  if (!active_ || m_.game_time_ms() - entry_ms_ < 2000) return;
  Entry& e = entries_[active_fn_];
  ++e.stats.abandoned;
  if (log_ && e.logged < 5) {
    ++e.logged;
    log_("native " + e.name + ": the original did not return within 2 s of game time; that call is not compared");
  }
  reset();
}

void Shadow::reset() {
  if (!active_) return;
  m_.memory().stop_journal();
  if (irq_depth_) { m_.memory().stop_journal2(); irq_depth_ = 0; }
  if (in_callee_) { m_.memory().stop_journal3(); m_.cpu().clear_return_watch(callee_watch_); in_callee_ = false; }
  m_.cpu().clear_return_watch(return_watch_);
  return_watch_ = 0;
  journal_.clear();
  active_ = false;
}

std::string Shadow::report() const {
  std::string out;
  char b[256];
  for (const auto& [addr, e] : entries_) {
    const Stats& s = e.stats;
    if (!s.calls) continue;
    std::snprintf(b, sizeof b,
                  "native %s (%x, %s): %llu calls, %llu same, %llu different, %llu skipped (outside world %llu, "
                  "nested %llu, not handled %llu, abandoned %llu), %llu replaced\n",
                  e.name.c_str(), addr, mode_name(e.mode), (unsigned long long)s.calls, (unsigned long long)s.same,
                  (unsigned long long)s.different, (unsigned long long)(s.outside + s.nested + s.not_handled + s.abandoned),
                  (unsigned long long)s.outside, (unsigned long long)s.nested, (unsigned long long)s.not_handled,
                  (unsigned long long)s.abandoned, (unsigned long long)s.replaced);
    out += b;
  }
  return out;
}

const std::map<uint32_t, Shadow::Stats>& Shadow::stats() const {
  stats_view_.clear();
  for (const auto& [addr, e] : entries_) stats_view_[addr] = e.stats;
  return stats_view_;
}

}  // namespace afu::dos
