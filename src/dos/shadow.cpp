// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/dos/shadow.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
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
    if (a == fixed_at) ++clock_reads;
    if (sequence && !sequence->empty() && a - fixed_at < 4) {
      const size_t i = clock_reads == 0 ? 0 : clock_reads - 1;
      return uint8_t((*sequence)[i < sequence->size() ? i : sequence->size() - 1] >> 8 * (a - fixed_at));
    }
    return original(a);
  }
  void w8(uint32_t a, uint8_t v) override { writes[a] = v; }
  // The game clock (at fixed_at): its reads counted; with `sequence`, the n-th read gives the
  // value the original read n-th (unless written).
  const std::vector<uint32_t>* sequence = nullptr;
  uint32_t fixed_at = 0, clock_reads = 0;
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
  // The original's reads of the game clock (instructions naming it; the CPU watches that address).
  m_.cpu().on_watch_read = [this] {
    if (irq_depth_ != 0 || frames_.empty() || m_.cpu().watch_address != clock_) return;
    const uint32_t v = m_.memory().read32(clock_);
    static const bool where = std::getenv("AFU_SHADOW_ALL") != nullptr;
    for (auto& f : frames_)
      if (!(in_callee_ && callee_frame_ == f->id)) {
        f->clock_reads.push_back(v);
        if (where) f->clock_eips.push_back(m_.cpu().eip - DosMachine::kProgramShift);
      }
  };
}

Shadow::~Shadow() {
  m_.cpu().on_hardware_interrupt = nullptr;
  m_.cpu().on_watch_read = nullptr;
  reset();
}

Shadow::Frame* Shadow::find_frame(uint64_t id, size_t* index) {
  for (size_t i = 0; i < frames_.size(); ++i)
    if (frames_[i]->id == id) {
      if (index) *index = i;
      return frames_[i].get();
    }
  return nullptr;
}

// Forgets a call being compared (no comparison).
void Shadow::drop_frame(size_t index) {
  Frame& f = *frames_[index];
  m_.memory().stop_journal(&f.journal);
  if (f.return_watch) m_.cpu().clear_return_watch(f.return_watch);
  if (in_callee_ && callee_frame_ == f.id) {
    m_.memory().stop_journal3();
    m_.cpu().clear_return_watch(callee_watch_);
    in_callee_ = false;
  }
  frames_.erase(frames_.begin() + ptrdiff_t(index));
  if (frames_.empty() && irq_depth_) { m_.memory().stop_journal2(); irq_depth_ = 0; }
}

void Shadow::on_interrupt(bool entering) {
  if (frames_.empty()) return;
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
  const uint64_t outside = m_.outside_events() - irq_outside_start_;
  std::vector<uint32_t> written;
  uint8_t now_page[Memory::kPageSize];
  for (const auto& [page, before] : irq_journal_) {
    const uint32_t base = page << Memory::kPageBits;
    mem.read(base, now_page, Memory::kPageSize);
    for (uint32_t k = 0; k < Memory::kPageSize; ++k)
      if (now_page[k] != before[k]) written.push_back(base + k);
  }
  for (auto& f : frames_) {
    f->irq_outside += outside;
    f->irq_written.insert(written.begin(), written.end());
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
  for (uint32_t exit : entries_[original].sig.loop_exits)
    m_.cpu().add_probe(exit + DosMachine::kProgramShift, [this, original](Cpu&) { on_loop_exit(original); });
  for (const auto& callee : entries_[original].sig.callees) {
    if (!callee_probes_.insert(callee.address).second) continue;
    const uint32_t address = callee.address;
    m_.cpu().add_probe(address + DosMachine::kProgramShift, [this, address](Cpu&) { on_callee_entry(address); });
  }
}

// A declared callee of a function being compared is called (directly from it or deeper): record
// its arguments, return value and the bytes it changes, for playing back to the native. The
// innermost compared call that declares it owns the record.
void Shadow::on_callee_entry(uint32_t address) {
  if (frames_.empty() || irq_depth_) return;
  Frame* owner = nullptr;
  int args = -1;
  for (size_t i = frames_.size(); i-- > 0 && !owner;) {
    for (const auto& c : entries_[frames_[i]->fn].sig.callees)
      if (c.address == address) { owner = frames_[i].get(); args = c.args; }
    for (const auto& c : frames_[i]->extra_callees)
      if (!owner && c.address == address &&
          (c.from == 0 || m_.memory().read32(m_.cpu().r[machine::ESP]) == c.from + DosMachine::kProgramShift)) {
        owner = frames_[i].get();
        args = c.args;
      }
  }
  if (!owner) return;
  // Already recording a callee: this call is part of it (its effects are in that recording).
  if (in_callee_) return;
  Cpu& c = m_.cpu();
  CalleeCall call;
  call.address = address;
  call.reads_at = owner->clock_reads.size();
  const uint32_t esp = c.r[machine::ESP];
  for (int i = 0; i < args; ++i) call.args.push_back(m_.memory().read32(esp + 4 + 4 * uint32_t(i)));
  owner->callee_calls.push_back(std::move(call));
  in_callee_ = true;
  callee_frame_ = owner->id;
  callee_outside_start_ = m_.outside_events();
  callee_irq_outside_start_ = owner->irq_outside;
  callee_start_ms_ = m_.game_time_ms();
  callee_journal_.clear();
  m_.memory().start_journal3(&callee_journal_);
  callee_watch_ = c.watch_return(m_.memory().read32(esp), esp + 4, [this](Cpu&) { on_callee_return(); });
}

void Shadow::on_callee_return() {
  Memory& mem = m_.memory();
  mem.stop_journal3();
  in_callee_ = false;
  callee_watch_ = 0;
  Frame* f = find_frame(callee_frame_);
  if (!f) { callee_journal_.clear(); return; }
  f->callee_outside += (m_.outside_events() - callee_outside_start_) - (f->irq_outside - callee_irq_outside_start_);
  f->callee_ms += m_.game_time_ms() - callee_start_ms_;
  CalleeCall& call = f->callee_calls.back();
  call.eax = m_.cpu().r[machine::EAX];
  // Changed bytes, and in the compared function's own stack (below its entry, not compared) all
  // bytes of the pages the callee touched: the native's stack there need not hold what the
  // original's own code had left (its locals, the frames of its inlined callees), and a byte
  // the callee wrote unchanged would be missed (a message written over a like one).
  const uint32_t stack_low = f->entry_esp >= 0x10000 ? f->entry_esp - 0x10000 : 0;
  for (const auto& [page, before] : callee_journal_) {
    const uint32_t base = page << Memory::kPageBits;
    for (uint32_t k = 0; k < Memory::kPageSize; ++k) {
      const uint32_t a = base + k;
      const uint8_t now = mem.read8(a);
      if (now != before[k] || (a >= stack_low && a < f->entry_esp)) call.writes.emplace_back(a, now);
    }
  }
  callee_journal_.clear();
}

void Shadow::on_loop_exit(uint32_t original) {
  const uint32_t esp = m_.cpu().r[machine::ESP] - uint32_t(entries_[original].sig.loop_exit_esp_delta);
  for (size_t i = frames_.size(); i-- > 0;)
    if (frames_[i]->fn == original && frames_[i]->entry_esp == esp) {
      on_return(frames_[i]->id);
      return;
    }
}

void Shadow::on_entry(uint32_t original) {
  Entry& e = entries_[original];
  Cpu& c = m_.cpu();
  if (e.sig.loop) {
    // The end of the previous pass (back at the head with the same stack pointer).
    for (size_t i = frames_.size(); i-- > 0;)
      if (frames_[i]->fn == original && frames_[i]->entry_esp == c.r[machine::ESP]) {
        on_return(frames_[i]->id);
        break;
      }
    if (e.mode == Mode::Replace) {
      ++e.stats.calls;
      ++e.stats.not_handled;
      return;
    }
  }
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
  if (compare_limit_ && e.stats.same + e.stats.timer + e.stats.different + e.stats.not_handled + e.stats.outside + e.stats.abandoned >= compare_limit_) {
    ++e.stats.enough;
    return;
  }
  // Inside an interrupt handler, or too deep: not compared.
  if (irq_depth_ || frames_.size() >= kMaxFrames) {
    ++e.stats.nested;
    return;
  }
  // Calls being compared whose stack slot this call reuses have been left without a return (the
  // game unwound the stack past them): they can no longer be compared, and their return watch
  // would match this call's return.
  const uint32_t esp_now = c.r[machine::ESP];
  for (size_t i = frames_.size(); i-- > 0;) {
    if (frames_[i]->entry_esp > esp_now) continue;
    ++entries_[frames_[i]->fn].stats.abandoned;
    drop_frame(i);
  }
  auto f = std::make_unique<Frame>();
  f->id = next_frame_id_++;
  f->fn = original;
  f->entry_esp = c.r[machine::ESP];
  f->regs[0] = c.r[machine::EAX];
  f->regs[1] = c.r[machine::EDX];
  f->regs[2] = c.r[machine::EBX];
  f->regs[3] = c.r[machine::ECX];
  f->regs[4] = c.r[machine::ESI];
  f->regs[5] = c.r[machine::EDI];
  f->regs[6] = c.r[machine::EBP];
  if (e.sig.dynamic_callees) {
    Memory& mem = m_.memory();
    try {
      f->extra_callees = e.sig.dynamic_callees([&mem](uint32_t a) { return mem.read32(a); }, f->entry_esp);
    } catch (const machine::PageFault&) {
      f->extra_callees.clear();
    }
    for (const auto& callee : f->extra_callees) {
      if (!callee_probes_.insert(callee.address).second) continue;
      const uint32_t address = callee.address;
      m_.cpu().add_probe(address + DosMachine::kProgramShift, [this, address](Cpu&) { on_callee_entry(address); });
    }
  }
  f->entry_outside = m_.outside_events();
  f->entry_ms = m_.game_time_ms();
  m_.memory().start_journal(&f->journal);
  if (!e.sig.loop) {
    const uint32_t ret = m_.memory().read32(f->entry_esp);
    const uint32_t after = f->entry_esp + 4 + (e.sig.callee_pops ? 4 * uint32_t(e.sig.stack_args) : 0);
    const uint64_t id = f->id;
    f->return_watch = c.watch_return(ret, after, [this, id](Cpu&) { on_return(id); });
  }
  frames_.push_back(std::move(f));
}

void Shadow::on_return(uint64_t frame_id) {
  size_t index = 0;
  Frame* f = find_frame(frame_id, &index);
  if (!f) return;
  f->return_watch = 0;
  // Calls compared inside this one that never returned (the stack was unwound past them).
  while (frames_.size() > index + 1) {
    ++entries_[frames_.back()->fn].stats.abandoned;
    drop_frame(frames_.size() - 1);
  }
  Memory& mem = m_.memory();
  mem.stop_journal(&f->journal);
  Entry& e = entries_[f->fn];
  const bool in_handler = irq_depth_ != 0 || (in_callee_ && callee_frame_ == f->id);  // returned inside a handler or callee
  if (in_handler || f->spoiled ||
      m_.outside_events() - f->irq_outside - f->callee_outside != f->entry_outside) {
    ++e.stats.outside;
  } else {
    compare(*f);
  }
  drop_frame(index);
}

namespace {
// The game clock as it was when the call began (from the page journal: the timer handler wrote it).
uint32_t clock_before(const Memory& mem, const Memory::Journal& journal, uint32_t clock) {
  uint32_t v = 0;
  for (uint32_t k = 0; k < 4; ++k) {
    const uint32_t a = clock + k;
    uint8_t byte;
    if (auto p = journal.find(a >> Memory::kPageBits); p != journal.end()) byte = p->second[a & (Memory::kPageSize - 1)];
    else byte = const_cast<Memory&>(mem).read8(a);
    v |= uint32_t(byte) << 8 * k;
  }
  return v;
}
}  // namespace

void Shadow::compare(Frame& f) {
  Memory& mem = m_.memory();
  Entry& e = entries_[f.fn];
  enum class Outcome { Compared, NotHandled, PageFault, Calls };
  std::vector<std::string> diffs;
  std::string problem;
  uint64_t result = 0;
  // replay: the native's reads of the game clock give the values the original read, in order
  // (the timer ticked during the call).
  uint32_t native_reads = 0;
  std::string call_trace;
  const auto run = [&](bool replay) -> Outcome {
    diffs.clear();
    problem.clear();
    call_trace.clear();
    ScratchGuest g(mem, f.journal);
    g.fixed_at = clock_;
    if (replay) g.sequence = &f.clock_reads;
    struct Count { ScratchGuest& g; uint32_t& out; ~Count() { out = g.clock_reads; } } count{g, native_reads};
    NativeCall call{g, f.entry_esp, f.regs[0], f.regs[1], f.regs[2], f.regs[3], DosMachine::kProgramShift};
    if (replay) call.live32 = [&g](uint32_t a) { return g.r32(a); };
    else call.live32 = [this](uint32_t a) { return m_.memory().read32(a); };
    call.esi = f.regs[4];
    call.edi = f.regs[5];
    call.ebp = f.regs[6];
    struct CallMismatch { std::string what; };
    size_t next_call = 0;
    const auto& callee_calls = f.callee_calls;
    const uint32_t stack_low = f.entry_esp >= 0x10000 ? f.entry_esp - 0x10000 : 0;
    call.guest_call = [&](uint32_t fn, const std::vector<uint32_t>& args) -> uint32_t {
      char b[200];
      if (next_call < callee_calls.size())
        std::snprintf(b, sizeof b, " %x@%u/%zu", fn, g.clock_reads, callee_calls[next_call].reads_at);
      else
        std::snprintf(b, sizeof b, " %x@%u", fn, g.clock_reads);
      call_trace += b;
      if (next_call >= callee_calls.size()) {
        std::snprintf(b, sizeof b, "native called %x, the original made no more calls", fn);
        throw CallMismatch{b};
      }
      const CalleeCall& rec = callee_calls[next_call++];
      // Variadic callees (MonoPrint, sprintf) are declared with their most arguments: the native
      // passes the ones it pushes, the recorded rest are whatever was on the stack.
      if (rec.address != fn || args.size() > rec.args.size() || !std::equal(args.begin(), args.end(), rec.args.begin())) {
        std::string got, want;
        for (uint32_t a : args) { std::snprintf(b, sizeof b, " %x", a); got += b; }
        for (uint32_t a : rec.args) { std::snprintf(b, sizeof b, " %x", a); want += b; }
        std::snprintf(b, sizeof b, "call %zu: native called %x(", next_call, fn);
        throw CallMismatch{b + got + std::string(" ), the original ") + [&] { char t[16]; std::snprintf(t, sizeof t, "%x(", rec.address); return std::string(t); }() + want + " )"};
      }
      // Not the interrupt handlers' writes during the callee (the timer's tick of the game clock):
      // those are the outside world's, which the native's reads see by the clock replay.
      // (Not on the stack, where the handlers' frames are written over by the callee's own.)
      for (const auto& [a, v] : rec.writes)
        if (!f.irq_written.count(a) || (a >= stack_low && a < f.entry_esp)) g.w8(a, v);
      return rec.eax;
    };
    std::string call_problem;
    try {
      result = e.fn(call);
      if (next_call < callee_calls.size())
        call_problem = "the original made " + std::to_string(callee_calls.size() - next_call) + " more calls";
    } catch (const NotHandled&) {
      return Outcome::NotHandled;
    } catch (const machine::PageFault&) {
      return Outcome::PageFault;  // the native code read memory that is not there
    } catch (const CallMismatch& m) {
      call_problem = m.what;
    }
    if (!call_problem.empty()) {
      problem = call_problem;
      return Outcome::Calls;
    }
    // Not compared: the function's own stack frame (below the return address) and its argument slots,
    // which belong to it during the call.
    const uint32_t frame_low = f.entry_esp >= 0x10000 ? f.entry_esp - 0x10000 : 0;
    const uint32_t frame_high = e.sig.loop ? f.entry_esp : f.entry_esp + 4 + 4 * uint32_t(e.sig.stack_args);
    std::map<uint32_t, uint8_t> changed;
    uint8_t now_page[Memory::kPageSize];
    for (const auto& [page, before] : f.journal) {
      const uint32_t base = page << Memory::kPageBits;
      mem.read(base, now_page, Memory::kPageSize);
      if (std::memcmp(now_page, before.get(), Memory::kPageSize) == 0) continue;  // written back as it was
      for (uint32_t k = 0; k < Memory::kPageSize; ++k) {
        if (now_page[k] == before[k]) continue;
        const uint32_t a = base + k;
        if (a >= frame_low && a < frame_high) continue;
        if (!f.irq_written.empty() && f.irq_written.count(a)) continue;  // written by an interrupt handler during the call
        changed[a] = now_page[k];
      }
    }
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
      if (changed.count(a) || f.irq_written.count(a)) continue;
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
    return Outcome::Compared;
  };
  Outcome outcome = run(false);
  // The timer ticked the game clock during the original's call (perhaps several times): the
  // native's reads come at no particular time. Run it again with the clock values the original
  // read; a match there is counted apart (timer).
  if ((outcome == Outcome::Calls || (outcome == Outcome::Compared && !diffs.empty())) && f.irq_written.count(clock_)) {
    const std::vector<std::string> first_diffs = diffs;
    const std::string first_problem = problem;
    if (run(true) == Outcome::Compared && diffs.empty()) {
      if (native_reads != f.clock_reads.size() && std::getenv("AFU_SHADOW_ALL") && log_) {
        std::string line = "replay count: " + e.name + " original " + std::to_string(f.clock_reads.size()) + ", native " + std::to_string(native_reads) + ":";
        char t[32];
        for (size_t i = 0; i < f.clock_reads.size(); ++i) {
          std::snprintf(t, sizeof t, " %x", i < f.clock_eips.size() ? f.clock_eips[i] : 0);
          line += t;
        }
        log_(line);
      }
      ++e.stats.timer;
      return;
    }
    if (std::getenv("AFU_SHADOW_ALL") && log_) {
      std::string line = "replay: original read the clock " + std::to_string(f.clock_reads.size()) + " times, native " +
                         std::to_string(native_reads) + ":";
      char t[32];
      for (size_t i = 0; i < f.clock_reads.size(); ++i) {
        std::snprintf(t, sizeof t, " %x@%x", f.clock_reads[i], i < f.clock_eips.size() ? f.clock_eips[i] : 0);
        line += t;
      }
      std::string what = problem;
      for (size_t i = 0; i < diffs.size() && i < 12; ++i) what += (i ? "; " : "") + diffs[i];
      log_(line + " | native calls:" + call_trace + " | " + what);
    }
    diffs = first_diffs;
    problem = first_problem;
  }
  if (outcome == Outcome::NotHandled) {
    ++e.stats.not_handled;
    return;
  }
  if (outcome == Outcome::PageFault) {
    ++e.stats.different;
    return;
  }
  if (outcome == Outcome::Calls) {
    ++e.stats.different;
    if (log_ && e.logged < 5) { ++e.logged; { char t[24]; std::snprintf(t, sizeof t, " [esp %x]", f.entry_esp); std::string extra;
      if (std::getenv("AFU_SHADOW_ALL")) {
        extra = " | native calls:" + call_trace + " | original calls:";
        char c[16];
        for (const auto& cc : f.callee_calls) { std::snprintf(c, sizeof c, " %x", cc.address); extra += c; }
      }
      log_("native " + e.name + " differs from the original: " + problem + t + extra); } }
    return;
  }
  char b[160];
  if (diffs.empty()) {
    ++e.stats.same;
    return;
  }
  ++e.stats.different;
  if (log_ && e.logged < 5) {
    ++e.logged;
    std::string line = "native " + e.name + " differs from the original (args";
    for (int i = 0; i < 4; ++i) {
      std::snprintf(b, sizeof b, " %x", mem.read32(f.entry_esp + 4 + 4 * uint32_t(i)));
      line += b;
    }
    line += "): ";
    if (std::getenv("AFU_SHADOW_ALL") && f.irq_written.count(clock_)) {
      std::snprintf(b, sizeof b, "[timer ticked %x -> %x] ", clock_before(mem, f.journal, clock_), mem.read32(clock_));
      line += b;
    }
    for (size_t i = 0; i < diffs.size() && i < (std::getenv("AFU_SHADOW_ALL") ? 200 : 6); ++i) line += (i ? "; " : "") + diffs[i];
    if (diffs.size() > 6) line += "; ... (" + std::to_string(diffs.size()) + " differences)";
    log_(line);
  }
}

void Shadow::tick() {
  for (size_t i = 0; i < frames_.size();) {
    const Frame& f = *frames_[i];
    double busy = m_.game_time_ms() - f.entry_ms - f.callee_ms;
    if (in_callee_ && callee_frame_ == f.id) busy -= m_.game_time_ms() - callee_start_ms_;
    if (busy < 2000) { ++i; continue; }
    Entry& e = entries_[frames_[i]->fn];
    ++e.stats.abandoned;
    if (log_ && e.logged < (std::getenv("AFU_SHADOW_ALL") ? 100u : 5u)) {
      ++e.logged;
      log_("native " + e.name + ": the original did not return within 2 s of game time; that call is not compared");
    }
    drop_frame(i);
  }
}

void Shadow::reset() {
  while (!frames_.empty()) drop_frame(frames_.size() - 1);
  if (in_callee_) { m_.memory().stop_journal3(); m_.cpu().clear_return_watch(callee_watch_); in_callee_ = false; }
  if (irq_depth_) { m_.memory().stop_journal2(); irq_depth_ = 0; }
}

std::string Shadow::report() const {
  std::string out;
  char b[256];
  for (const auto& [addr, e] : entries_) {
    const Stats& s = e.stats;
    if (!s.calls) continue;
    std::snprintf(b, sizeof b,
                  "native %s (%x, %s): %llu calls, %llu same, %llu different, %llu skipped (outside world %llu, "
                  "nested %llu, not handled %llu, abandoned %llu), %llu replaced, %llu not compared (enough), %llu same once the timer's tick is counted\n",
                  e.name.c_str(), addr, mode_name(e.mode), (unsigned long long)s.calls, (unsigned long long)s.same,
                  (unsigned long long)s.different, (unsigned long long)(s.outside + s.nested + s.not_handled + s.abandoned),
                  (unsigned long long)s.outside, (unsigned long long)s.nested, (unsigned long long)s.not_handled,
                  (unsigned long long)s.abandoned, (unsigned long long)s.replaced, (unsigned long long)s.enough, (unsigned long long)s.timer);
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
