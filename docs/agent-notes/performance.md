# Performance findings (2026-11-29, updated 2026-12-05)

## Where the time goes (sampled eip at the end of each emulated millisecond, headless runner AFU_PROFILE)
- Intro film + bridge: film/audio sync polling (0x17fd0 -> SOS "bytes played" 0xb5167) ~35%, keyboard buffer polling (0x36bed/0x282b4/0x283d0/0x28500) ~28%, TMM film decoder (0xe4726, 0xe5740, 0xe43c5) ~19%, FVF frame handling (0x17304, 0x16cec) ~14%.
- Tactical combat (Worf delegated): dirty-line screen flush 0x343ee 61% (walks all 480 rows; mostly called repeatedly while waiting), window manager newwins 0x1b787/0x1aab0 23%, 3D engine under 5%.
- Astrogation (opening the star map): real work, not waiting, for a few seconds; on the device VM about 3x the host time of the bridge per game second.
- Conclusion: the game is mostly wait-bound, like on a 486. Rewriting hot functions natively would not change how it feels; skipping the waiting does.

## Done
- Lazy flags + cheaper fetch: ~15% fewer host instructions per guest instruction (~163).
- Wait skipping: the CPU counts instructions that name the game clock 0x159554 directly ([disp32]/moffs); after 8 reads within one timer tick the rest of each ms is not emulated until an interrupt (timer, SB, mouse) is delivered. Tactical: 30 s game time = 1.8 s emulation instead of 11.8 s. AFU_NOSKIP disables it in the headless runner.
- **Freeze fix (2026-12-05, on main, in the 0.1.2-alpha draft release):** skipping also requires the CPU's interrupt flag. Before, if the game turned interrupts off right after its clock reads (briefly around screen updates, e.g. at 0xb3e49 after a VESA bank switch), no interrupt could end the skip and the game froze on a black screen with "speed: 0.0 M instructions/s" in openafu-emu.log. Reproduced from the maintainer's F12 snapshot by forcing the skip state after loading (load_state does not keep the skip counter, so a plain reload ran on). Affected 0.1.0 and 0.1.1. (Note: F12 saves a snapshot in the emulator build; check what F12 does in openafu.)
- Sound-card pacing in emu_main.cpp (game runs to keep ~100 ms audio queued) replaces clock pacing + ratio correction (which clicked).

## Known: astrogation sound on slower hosts (decided 2026-12-05: wait for native code)
- The maintainer heard slow, warbling sound on the destination/warp screen (log: "sound nearly ran dry" 18-19 times with ~50 slow frames in two 10 s windows). The emulated sound is correct: a headless WAV of the screen matches astro.rac at speed 1.0 (correlation 0.86 with Data's voice mixed in).
- Cause: the automatic CPU speed never goes below kCpuMin = 30,000 instructions per game ms (emu_main.cpp); when the host cannot emulate that in real time, game time falls behind and the audio queue drains.
- One-line mitigation tried and NOT kept (the maintainer's decision): kCpuMin 15,000. The maintainer prefers to fix it once the star map runs as native code, which removes the emulation cost there.

## Not worth it now
- Native rewrites of 0x343ee / window manager / polling functions (they are mostly waiting).
- clang vs gcc/MSVC: no gain.

## Later options
- Decoded-instruction cache (2-3x on real work) if heavier scenes need it; would also help the astrogation case.
- Native replacements for enhancement reasons (renderer, sound) per the hybrid plan, not for speed.
