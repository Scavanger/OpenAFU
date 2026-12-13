# M3 status: the C++/SDL3 engine runs the original game (2026-11-29)

Pushed to GitHub main at that time. CI builds Windows and uploads `openafu-emu.exe` as artifact `openafu-windows`. Repo URL is https://github.com/raistlen007/OpenAFU (case changed). (Standing rule since: never push or publish without the maintainer's express permission.)

## What exists
- `src/machine`: own x86 interpreter (386 integer + x87), Memory with page faults, Host interface, function hooks. Lockstep vs Unicorn: bridge snapshot 3,000,000 instructions equal (only legal REP-interruption differences); film decoder snapshots (taken from the C++ engine itself, format AFURAW02 incl. x87 state) 3.5 million instructions equal. Tools: `tests/machine_lockstep.cpp`; reference tracer kept outside the repo (`trace.py`, reads AFUSNAP1 and AFURAW02).
- Instruction sweep: every distinct instruction form in the code object (capstone linear sweep, 1,400 forms) executed once in the core. All x87 forms supported. Unsupported leftovers are non-code bytes (arpl, bound, movnti, int1, paddd, fxrstor) and privileged CPU-detection code near Ghidra 0xc6c46-0xc6d69 (smsw handled; sidt, mov cr0 not).
- `src/dos`: LE loader, DosMachine (DOS files with copy-on-write into a write folder, find first/next, DPMI incl. descriptor services 0000/0003/0006-000C, VESA banked window with modes 100-105 (8-bit), 10D-10F and 110-112 (15/16/24-bit), mode switch clears the picture, old BIOS modes 03/13, mouse driver + handler callback, PIT timer, IRQ1 keyboard, DAC palette 6/8-bit). Game console text appended to the stop reason.
- Default `sttng.ini` written by OpenAFU when missing: Movies=ON, Video=HI16, sound off. (The game's own defaults turn movies off.)
- `src/platform/emu_main.cpp`: resizable window, 4:3 letterbox, F11 / Alt+Enter borderless fullscreen, texture follows the film's video mode. Portable: `openafu.ini`, `save/`, `openafu-emu.log` next to the exe.
- `tests/dos_run.cpp`: headless runner; `AFU_EVENTS="ms:m:x:y:buttons,ms:k:scancode,ms:shot,ms:n"` (n = snapshot).

## Verified
- Boot to the bridge, mouse (move, click closes captain's log), keyboard (Esc skips intro), timer 72.8 Hz (PIT divisor 16384).
- The maintainer's PC (first build): 55-60 M instructions/s, matches the 60,000/ms target. 3D tactical view crashed on FSTP1 after FPTAN (fixed). Intro film did not play because Movies=OFF (fixed); in Video=HI8 the film was dark and left text behind; in HI16 it plays cleanly (Enterprise at warp), in a 320x200-sized box centred on 640x480.
- The intro animation is paced by CPU speed, not the timer.

## Not done yet (as of 2026-11-29)
- Sound (next: replace HMI SOS DIGI functions natively) — later done with a Sound Blaster emulation, see sound.md.
- Confirm on the maintainer's PC: tactical view, full intro film, return from films to 8-bit modes.
- Unicode paths in DosMachine (fopen with narrow strings).
