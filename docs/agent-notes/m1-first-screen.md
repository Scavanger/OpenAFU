# M1 result: first screens drawn by the original game code — PASSED (2026-11-29)

The original STTNG.OVL (loaded at run time from the user's own copy) runs in the Python+Unicorn prototype (`Study/build/lift/host.py`, `boot_ck.py`) and draws, into our own frame buffer: the legal/title screen (`frame1.png`) and then the opening bridge scene with the captain's-log text and the mouse pointer (`frame3.png`), all by original code, all at 640x480x8.

## What it took (findings to keep)
- LE loader (`le_load.py`): 2 objects, code 0x10000 (size 0xd889a), data 0xf0000 (size 0x1821b0), entry 0xb2554, stack top = data base + size. Page data starts at file offset 0x780a4. Fixups applied by our loader. `build(path, delta)` relocates the whole image (prototype uses delta 0x7ff0000).
- Unicorn quirk: without a flat GDT, the first segment-register load switches the stack to 16-bit addressing, so `[esp+N]` reads zero. Fix: flat GDT (0x08 code, 0x10 data) and explicit segment register writes.
- The game's code region overlaps the VGA window 0xA0000-0xAFFFF, and the game draws through the banked window (INT 10h 4F05 bank switch), not the linear frame buffer. Fix: relocate the loaded image so 0xA0000 is free, map it as a window, and on each bank switch copy window -> frame buffer and load the new bank.
- DOS file handles must be recycled lowest-free-first (>= 5), like DOS. The Watcom runtime only supports ~20 handles; with ever-increasing handle numbers every read silently failed after ~15 opens (symptom: fonts/SPRITE.LST loaded as zeros, then "SpriteFileName" error exit 6).
- DPMI 0101 (free DOS memory) must be accepted; low memory 0x10000-0xA0000 must be mapped for DOS blocks.
- Host stands in for: DOS INT 21h file/time/vector functions (find first/next over Extracted/Game, Files, Install), DPMI (31h incl. simulate real-mode int, memory, selectors), VESA 4F00/4F01/4F02/4F05, mouse INT 33h, timer IRQ0 injection, port 3DA retrace toggling, palette DAC capture.
- Tooling: `boot_ck.py BUDGET [--fresh]` runs in ~2-minute slices with save/resume (`EVENTS="slice:x:y:buttons:flags,..."` injects mouse events); `mtrace.py` traces malloc sizes.

## Mouse (M2, in progress at the time)
- Game uses INT 33h: 00 reset, 07/08 range (0..5112 x 0..3832, i.e. pixel*8), 0F, 04 set position, 24 driver info, 0C event handler (mask 0x1f; handler at Ghidra 0x348fd, divides CX/DX by 8), plus polling of 05/06 (button press/release counts) ~60k times.
- Host: `mouse_event(x_pixels, y_pixels, buttons, flags)` scales by 8, updates press/release counters, and calls the game's handler like the driver (registers saved/restored via stub at 0x3010). Verified: an injected move to (200,150) sets the game's cursor variables to (199,149) and the arrow is drawn there.
- Open: old cursor images stayed on screen after moves during tests (possible background-restore/bank window coherence issue, or an artefact of resuming checkpoints) — recheck in a straight run.
- Keyboard (IRQ1/port 0x60) not done yet at the time.

## Speed note
The Python+Unicorn prototype needs several minutes of wall time to reach the bridge; real-time play needs the C++ host with a fast x86 core (M3).

## Requirements noted
- Final engine runs in a normal window with an option for borderless fullscreen (no exclusive fullscreen).

## Next (as of 2026-11-28; all done since, see m3-engine-status.md)
- Keyboard, then audio; check cursor artefact.
- Replace the Python prototype by C++/SDL3 host; resolve x86-core licence (Unicorn is GPL-2 only vs repo GPL-3.0-or-later; options: DOSBox core GPL-2.0+, or own interpreter).
- Then hook native ports (script interpreter, conversations, loaders) as the first function replacements.
