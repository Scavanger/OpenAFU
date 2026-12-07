// SPDX-License-Identifier: GPL-3.0-or-later
// Moving the game to native code one function at a time, with the original as the judge.
//
// A native function stands in for one function of the original program (by its address). Each
// one is in one of three modes:
//   - off:     the original runs, the native one is not used;
//   - shadow:  the original runs and the game uses its result; at the return, the native function
//              runs on memory as it was at the call (its writes go to a scratch area) and the two
//              are compared: the return value, and every byte the original changed outside its own
//              stack frame against every byte the native one wrote. Calls during which the game
//              touched the outside world (DOS, ports, interrupts) are skipped, not compared;
//   - replace: the native function runs instead of the original.
// Counts and the first differences go to the log; report() sums them up.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include "afu/dos/dos_machine.h"

namespace afu::dos {

// Guest memory as native code sees it.
class Guest {
 public:
  virtual ~Guest() = default;
  virtual uint8_t r8(uint32_t a) = 0;
  virtual void w8(uint32_t a, uint8_t v) = 0;
  virtual uint16_t r16(uint32_t a) { return uint16_t(r8(a) | r8(a + 1) << 8); }
  virtual uint32_t r32(uint32_t a) { return uint32_t(r16(a)) | uint32_t(r16(a + 2)) << 16; }
  virtual void w16(uint32_t a, uint16_t v) { w8(a, uint8_t(v)); w8(a + 1, uint8_t(v >> 8)); }
  virtual void w32(uint32_t a, uint32_t v) { w16(a, uint16_t(v)); w16(a + 2, uint16_t(v >> 16)); }
};

// Thrown by a native function for a case it does not handle (the original then decides).
struct NotHandled {
  std::string why;
};

// One call: its arguments and memory.
struct NativeCall {
  Guest& mem;
  uint32_t esp = 0;               // at the call: [esp] is the return address
  uint32_t eax = 0, edx = 0, ebx = 0, ecx = 0;  // registers at the call (Watcom register calls)
  uint32_t shift = 0;             // where the program is loaded: original address + shift = guest address
  uint32_t esi = 0, edi = 0, ebp = 0;  // more registers at the call (hand-written assembly routines)
  uint32_t arg(int i) { return mem.r32(esp + 4 + 4 * uint32_t(i)); }  // stack argument i (cdecl)
  uint32_t at(uint32_t original) const { return original + shift; }    // guest address of a program address
  // Calls an original function (program address `original`, cdecl) and returns its EAX. Only
  // the functions listed in the native's Signature::callees may be called. In shadow mode the
  // call the original made is played back and checked (same function, same arguments, same
  // order). In replace mode original functions are not called from native code (they may run
  // for a long time, wait for the clock or for input): call() throws NotHandled there, and the
  // original does the whole call, or the native hands over with `resume`.
  std::function<uint32_t(uint32_t, const std::vector<uint32_t>&)> guest_call;
  uint32_t call(uint32_t original, const std::vector<uint32_t>& args) {
    if (!guest_call) throw NotHandled{"no calls to original functions here"};
    return guest_call(original, args);
  }
  // Shadow mode: the game's memory as it is now (at the original's return), for values an interrupt
  // handler changes during the call that the original reads again late (the game clock). Unset:
  // read `mem`.
  std::function<uint32_t(uint32_t)> live32;
  uint32_t read_live32(uint32_t a) { return live32 ? live32(a) : mem.r32(a); }
  // Replace mode only: true while the native's changes go into the game.
  bool replacing = false;
  // Replace mode: set by a native that did the first part of the work itself and lets the
  // original continue from the middle of the function. Called after the native's writes reached
  // the game, instead of returning to the caller; it must set up the original's stack frame and
  // EIP exactly as the original would have them at that point.
  std::function<void(machine::Cpu&)> resume;
};

// Returns EAX, and EDX in the upper half for functions that return EDX:EAX.
using NativeFn = std::function<uint64_t(NativeCall&)>;

// How a function is called, so that the comparison knows what belongs to the caller.
struct Signature {
  // Al / Ax: a bool, char or short result; the rest of EAX holds whatever the original left there
  // (callers do not read it), so only AL / AX is compared and set.
  enum class Returns { Nothing, Eax, EdxEax, Al, Ax };
  int stack_args = 0;            // dword arguments on the stack (the function may change these slots)
  Returns returns = Returns::Eax;
  bool callee_pops = false;      // the function removes its stack arguments (else the caller: cdecl)
  // Original functions the native calls through NativeCall::call (address, stack arguments).
  // `from`: for dynamic callees, the return address (program address) of the call site that calls
  // through the pointer (0: any) — the same routine called from elsewhere is not this callee.
  struct Callee { uint32_t address; int args; uint32_t from = 0; };
  std::vector<Callee> callees = {};
  // Callees known only at the call (function pointers in the game's data): given a reader of the
  // game's memory (guest addresses) and the entry ESP, the program addresses to treat as declared
  // callees for this call.
  std::function<std::vector<Callee>(const std::function<uint32_t(uint32_t)>&, uint32_t)> dynamic_callees = {};
  // A loop body instead of a function: the address is a loop head inside a function; one "call" is
  // one pass, from the head back to it (or to one of `loop_exits`) at the same stack pointer. The
  // native gets ESP/EBP as at the head; the function's locals (above ESP) are compared like any
  // memory. Shadow mode only.
  bool loop = false;
  std::vector<uint32_t> loop_exits = {};
  // A range that ends at one of `loop_exits` with ESP = entry ESP + this (a prologue: negative).
  int32_t loop_exit_esp_delta = 0;
};

class Shadow {
 public:
  enum class Mode { Off, Shadow, Replace };
  struct Stats {
    uint64_t calls = 0, same = 0, different = 0, outside = 0, nested = 0, not_handled = 0, replaced = 0, abandoned = 0;
    uint64_t enough = 0;  // not compared: the function already had compare_limit comparisons
    uint64_t timer = 0;   // same when run again with the game clock as the timer left it
  };

  explicit Shadow(DosMachine& machine);
  ~Shadow();
  // Where messages go (first differences per function, ...).
  void set_log(std::function<void(const std::string&)> log) { log_ = std::move(log); }
  // Stop comparing a function after this many calls watched (compared, not handled, outside world
  // or abandoned; 0: no limit), to keep long test
  // runs with many shadowed functions fast.
  void set_compare_limit(uint64_t n) { compare_limit_ = n; }

  // Register a native stand-in for the original function at `original` (program address).
  void add(uint32_t original, std::string name, Signature sig, NativeFn fn, Mode mode);
  // Call regularly (each frame): gives up a comparison whose call has not returned within 2 s of
  // game time (the game shut down inside it, a long loop of its own, ...). Time spent in a
  // declared callee (a conversation or a hail waiting for the player) does not count.
  void tick();
  // After loading a machine state: forget a comparison in progress.
  void reset();
  // One line per function with calls: counts.
  std::string report() const;
  const std::map<uint32_t, Stats>& stats() const;

 private:
  struct Entry {
    std::string name;
    Signature sig;
    NativeFn fn;
    Mode mode = Mode::Off;
    Stats stats;
    int logged = 0;
  };
  void on_entry(uint32_t original);
  void on_return(uint64_t frame_id);
  void on_interrupt(bool entering);
  void on_callee_entry(uint32_t address);
  void on_loop_exit(uint32_t original);
  void on_callee_return();

  DosMachine& m_;
  std::function<void(const std::string&)> log_;
  std::map<uint32_t, Entry> entries_;
  mutable std::map<uint32_t, Stats> stats_view_;
  // Calls being compared. A call to a shadowed function inside another one being compared is
  // compared too, on its own (its own journal, from its own start); up to kMaxFrames deep.
  static constexpr size_t kMaxFrames = 8;
  struct CalleeCall {  // a call to a declared callee, for playing back to the native
    uint32_t address = 0, eax = 0;
    size_t reads_at = 0;  // the original's clock reads before this call (for the debug log)
    std::vector<uint32_t> args;
    std::vector<std::pair<uint32_t, uint8_t>> writes;  // bytes the callee changed
  };
  struct Frame {
    uint64_t id = 0;
    uint32_t fn = 0, entry_esp = 0;
    uint32_t regs[7] = {};  // EAX EDX EBX ECX ESI EDI EBP
    uint64_t entry_outside = 0;
    double entry_ms = 0;
    machine::Memory::Journal journal;
    // Hardware interrupts during the call: what their handlers wrote is left out of the
    // comparison, and their own contact with the outside world (ports, ...) does not count.
    uint64_t irq_outside = 0;
    std::unordered_set<uint32_t> irq_written;
    int return_watch = 0;
    std::vector<CalleeCall> callee_calls;
    std::vector<Signature::Callee> extra_callees;  // Signature::dynamic_callees for this call
    uint64_t callee_outside = 0;
    double callee_ms = 0;  // game time spent in recorded callees (not counted toward the 2 s limit)
    bool spoiled = false;  // something made this call impossible to compare (counted as outside world)
    std::vector<uint32_t> clock_reads;  // the game clock as the original read it, in order (not in callees)
    std::vector<uint32_t> clock_eips;   // where (AFU_SHADOW_ALL only)
  };
  std::vector<std::unique_ptr<Frame>> frames_;
  uint64_t compare_limit_ = 0;
  // The game clock (0x159554), which the timer interrupt ticks.
  uint32_t clock_ = 0x159554 + DosMachine::kProgramShift;
  uint64_t next_frame_id_ = 1;
  Frame* find_frame(uint64_t id, size_t* index = nullptr);
  void compare(Frame& f);
  void drop_frame(size_t index);
  int irq_depth_ = 0;
  uint64_t irq_outside_start_ = 0;
  machine::Memory::Journal irq_journal_;
  // One declared callee call is recorded at a time (for the frame that owns it).
  bool in_callee_ = false;
  uint64_t callee_frame_ = 0;
  int callee_watch_ = 0;
  uint64_t callee_outside_start_ = 0, callee_irq_outside_start_ = 0;
  double callee_start_ms_ = 0;
  machine::Memory::Journal callee_journal_;
  std::unordered_set<uint32_t> callee_probes_;
};

// The native functions written so far (see natives.cpp), each in the mode chosen for it by name in
// `modes` ("name" -> mode; "*" for all others; none: off).
void add_natives(Shadow& shadow, const std::map<std::string, Shadow::Mode>& modes);

}  // namespace afu::dos
