# Hybrid engine plan (decided 2026-11-29, replaces "port everything first")

(Historical. Since 2026-12-05 the project moves to system-by-system native rewrites, see away-screen-native.md and combat-port-plan.md; the emulator build remains as the reference and test harness.)

## Why
Hand-porting all 2,444 functions before anything is playable was estimated at 40-75 sessions. The lifter proof (`lifter-proof.md`) showed conversion is cheap but per-function testing is not (12% strictly verified on a random sample). The maintainer's condition: much faster, accurate, understandable later, or the project is abandoned.

## Approach (the OpenRCT2 route)
1. OpenAFU hosts the ORIGINAL game logic (the user's own STTNG.OVL, loaded at run time, never distributed) inside a 32-bit x86 core.
2. OpenAFU supplies the machine around it natively with SDL3: window/picture, mouse, keyboard, timer, sound, file access.
3. The game is then playable in our engine early and is exact by construction.
4. Functions/modules are replaced one at a time by clean native C++ (hooks at function addresses). The game stays playable throughout; every replacement is checked by running original vs replacement on live game states (record at function entry, compare at exit). This also solves the "no realistic test inputs" problem found in the lifter proof.
5. Order of replacement = what people want to change first (screen/UI, save format, scripts/conversations - the existing ports are the first replacements), then the rest. Lifted code (`Study\build\lift`) is an optional shortcut for leaf/data code.
6. End state is still a fully native engine; until then the engine needs STTNG.OVL as well as the data files.

## Evidence so far
- Boot probe (`boot-probe.md`): main (0x13c99) runs in Unicorn until it needs sttng.ini, then file access, then the keyboard setup at 0x36a54/0x36c56 (reads BIOS data at 0x417, keyboard controller ports 0x60/0x64).
- Hardware surface census (per-function disassembly of all 2,444 functions): int 21h (DOS) 70 sites in 34 functions; int 31h (DPMI) 64 sites in 34 functions; int 10h (video/VESA) 30 sites in 15 functions; int 33h (mouse) 16 sites in 7 functions; a few int 16h/2Fh/4Bh/8; port I/O in 41 functions; cli/sti/iret in 26. Almost all of it sits in 0x34000-0x36fff (hand-written platform code inside "lib/win.cpp or objects/awayteam.cpp") and the Watcom runtime (>= 0xb0000). So the machine layer is bounded: roughly 100 functions touch hardware.

## Open technical points (as of 2026-11-29)
- Where to emulate: at the interrupt level (int 21h/31h/10h/33h + ports + low memory; general, lets the Watcom runtime and its startup run unmodified, needs the real program entry and a flat GDT) or at function level (replace fopen/fread/malloc and the platform functions in 0x34000-0x36fff directly). Likely a mix: interrupts for DOS/DPMI, function-level for video present, mouse, sound (HMI SOS drivers HMIDRV.386 are not worth emulating).
- x86 core licence: decided later, own interpreter (see core-decision.md).
- STTNG.OVL layout: MZ stub + bound LE; the LE header offset is not at 0x3c of the file (parse properly to get entry point, objects, fixups). Current work uses Ghidra memory dumps (`sttng_code.bin`, `sttng_data.bin`).
- sttng.ini is written by SETUP.EXE; generate one (keys: Audio, Port, Video, Sound, Music, Voices, Movies, Advice, VolMusic, VolSound, Dialogs, Scale, DPixel, Path, UniVESA).
- Interrupt-driven code (timer, keyboard, mouse callback, audio hook) must be driven by the host at safe points.

## Milestones
M1 (pass/fail test for the approach): the game's first screen (legaleze.spr / title) rendered from the original code into our own window (prototype in Python+Unicorn is acceptable for the proof). Budget: 2-3 sessions. If not reached, report plainly. (Passed, see m1-first-screen.md.)
M2: main menu / bridge reachable with mouse input.
M3: same host in C++/SDL3 in the repo, with the existing native ports (script interpreter, conversations, loaders) hooked in as the first replacements. (Done, see m3-engine-status.md.)
M4+: replace by priority; publish architecture docs alongside.
