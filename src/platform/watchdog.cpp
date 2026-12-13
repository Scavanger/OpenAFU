// Sweep tools: backtraces (DbgHelp, names from the PDB next to the program when there is one, else
// module offsets) and the freeze watchdog. See watchdog.h.
#include "watchdog.h"

#include <chrono>
#include <cstdio>
#include <mutex>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dbghelp.h>
#pragma comment(lib, "dbghelp.lib")
#endif

namespace afu::platform {

#ifdef _WIN32
namespace {
std::mutex g_sym;  // DbgHelp is single-threaded
bool g_sym_ready = false;

void sym_init() {
  if (g_sym_ready) return;
  SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES);
  SymInitialize(GetCurrentProcess(), nullptr, TRUE);
  g_sym_ready = true;
}

std::string name_of(DWORD64 addr) {
  alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 256];
  auto* s = reinterpret_cast<SYMBOL_INFO*>(buf);
  s->SizeOfStruct = sizeof(SYMBOL_INFO);
  s->MaxNameLen = 255;
  DWORD64 disp = 0;
  char out[400];
  if (SymFromAddr(GetCurrentProcess(), addr, &disp, s)) {
    IMAGEHLP_LINE64 line{};
    line.SizeOfStruct = sizeof line;
    DWORD ld = 0;
    if (SymGetLineFromAddr64(GetCurrentProcess(), addr, &ld, &line)) {
      const char* f = line.FileName;
      for (const char* p = f; *p; ++p)
        if (*p == '\\' || *p == '/') f = p + 1;
      std::snprintf(out, sizeof out, "%s (%s:%lu)", s->Name, f, line.LineNumber);
    } else {
      std::snprintf(out, sizeof out, "%s+0x%llx", s->Name, static_cast<unsigned long long>(disp));
    }
    return out;
  }
  HMODULE m = nullptr;
  GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                     reinterpret_cast<LPCSTR>(addr), &m);
  char mod[MAX_PATH] = "?";
  if (m) {
    GetModuleFileNameA(m, mod, MAX_PATH);
    char* b = mod;
    for (char* p = mod; *p; ++p)
      if (*p == '\\') b = p + 1;
    std::snprintf(out, sizeof out, "%s+0x%llx", b, static_cast<unsigned long long>(addr - reinterpret_cast<DWORD64>(m)));
  } else {
    std::snprintf(out, sizeof out, "0x%llx", static_cast<unsigned long long>(addr));
  }
  return out;
}

std::string walk(HANDLE thread, CONTEXT& c, int skip) {
  STACKFRAME64 f{};
  DWORD machine = IMAGE_FILE_MACHINE_AMD64;
  f.AddrPC.Offset = c.Rip;
  f.AddrFrame.Offset = c.Rbp;
  f.AddrStack.Offset = c.Rsp;
  f.AddrPC.Mode = f.AddrFrame.Mode = f.AddrStack.Mode = AddrModeFlat;
  std::string out;
  for (int n = 0; n < 40; ++n) {
    if (!StackWalk64(machine, GetCurrentProcess(), thread, &f, &c, nullptr, SymFunctionTableAccess64, SymGetModuleBase64, nullptr))
      break;
    if (f.AddrPC.Offset == 0) break;
    if (n < skip) continue;
    if (!out.empty()) out += " <- ";
    out += name_of(f.AddrPC.Offset);
  }
  return out;
}
}  // namespace

std::string backtrace_here(int skip) {
  std::lock_guard<std::mutex> lk(g_sym);
  sym_init();
  CONTEXT c{};
  RtlCaptureContext(&c);
  return walk(GetCurrentThread(), c, skip);
}

std::string backtrace_thread(void* h) {
  if (!h) return "(no thread)";
  std::lock_guard<std::mutex> lk(g_sym);
  sym_init();
  HANDLE t = static_cast<HANDLE>(h);
  if (SuspendThread(t) == DWORD(-1)) return "(cannot suspend)";
  CONTEXT c{};
  c.ContextFlags = CONTEXT_FULL;
  std::string out = GetThreadContext(t, &c) ? walk(t, c, 0) : "(no context)";
  ResumeThread(t);
  return out;
}

void* current_thread_handle() {
  HANDLE h = nullptr;
  DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &h, 0, FALSE, DUPLICATE_SAME_ACCESS);
  return h;
}
#else
std::string backtrace_here(int) { return "(no backtrace)"; }
std::string backtrace_thread(void*) { return "(no backtrace)"; }
void* current_thread_handle() { return nullptr; }
#endif

Watchdog::Watchdog(Report on_freeze, void* main_thread, void* runner_thread)
    : on_freeze_(std::move(on_freeze)), main_(main_thread), runner_(runner_thread) {
  thread_ = std::thread([this] { run(); });
}

Watchdog::~Watchdog() {
  quit_ = true;
  if (thread_.joinable()) thread_.join();
}

void Watchdog::run() {
  using clk = std::chrono::steady_clock;
  std::uint64_t last_frames = frames_.load();
  std::int32_t last_clock = clock_.load();
  auto frame_at = clk::now(), clock_at = clk::now();
  bool frame_reported = false, clock_reported = false;
  while (!quit_) {
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    const auto now = clk::now();
    const std::uint64_t f = frames_.load();
    const std::int32_t c = clock_.load();
    if (f != last_frames || hold_) {
      last_frames = f;
      frame_at = now;
      frame_reported = false;
    }
    if (c != last_clock || !busy_ || paused_ || hold_) {
      last_clock = c;
      clock_at = now;
      clock_reported = false;
    }
    if (!frame_reported && now - frame_at > std::chrono::seconds(5)) {
      frame_reported = true;
      on_freeze_("FREEZE main loop: no frame for 5 s; main: " + backtrace_thread(main_) +
                 (busy_ ? "; script: " + backtrace_thread(runner_) : std::string()));
    }
    if (!clock_reported && !frame_reported && now - clock_at > std::chrono::seconds(10)) {
      clock_reported = true;
      on_freeze_("FREEZE script busy and the clock stopped for 10 s; script: " + backtrace_thread(runner_));
    }
  }
}

}  // namespace afu::platform
