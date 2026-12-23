# GitHub issue #3: "Combat stopped: memory fc56007c outside the arena (write)" (2026-12-14)

## Report
- Ange1u5 (GitHub) and a Discord tester, OpenAFU 0.2.0-alpha, Windows. Sector M'kyru, opening battle with Pentara's Garidian warbird.
- Tester 1: after breaking the tractor beam, Pentara threatens and the error appears.
- Tester 2: same error; afterwards, pressing Tactical in M'kyru ends combat at once with the same message, so combat can't be entered at all.
- The message comes from `CombatSession::run` (src/platform/combat_screen.cpp) catching `ArenaFault`: the native combat wrote to 0xfc56007c, which is not mapped in the arena.

## How to reproduce (headless, on the device VM)
- Linux build of the current source (18d46ea) in the device VM's scratch space (`~/i3`). cmake/ninja via `pip install --user`; SDL3 fetched by CMake. Build is about 1 minute.
- The CD image copied into the VM (`~/i3/afu.bin`); reading it from the mount makes start-up very slow.
- openafu.ini needs `startup=off` and `movies=off`, and the env needs `AFU_NO_LAUNCHER=1`. Otherwise the start-up screens wait forever with the dummy video driver.
- `AFU_SAVE=save/savegame/savegame.0` (new game on the bridge in M'kyru), `AFU_CLICK="1500,320,100;3000,370,165"` closes the captain's log and presses Tactical. Combat begins; about 7 s later Pentara's "You and I are not finished, Picard" (conversation 95,29,52) comes on the viewer.
- Not obvious: AFU_SHOTS and the main-loop test clicks don't run while combat has its turn. Use AFU_COMBATSHOTS / AFU_COMBATCLICK (times count from the battle's start).

## Findings so far
- That conversation is started from inside the torpedo-hit code: torpedoes (weapons.cpp:129) → torpedo_damage (damage.cpp:444) → ship_status (ai.cpp:711) → script_effects (ai.cpp:637) → host 0x63278 → talk. Whatever the conversation leaves behind is handled straight after it in script_effects, then the torpedo loop continues (`m.w8(t + 1, 0)`, 0x210e90).
- In about 15 headless runs (classic drawing, delegate on, several combat option settings) the fault did NOT occur. After Pentara's line the battle continues with no error.
- Not the cause:
  - the encounter number alone: AFU_ENCOUNTER over −1..46 never gives fc56007c;
  - enhanced drawing: GpuCapture only reads the arena;
  - the value 0xfc56007c: it is not stored anywhere in the game data or saves, so it is computed at run time.
- Possible clue: the address reads as two 16-bit halves, 0x007c (124) and 0xfc56 (−938), as if a pair of coordinates were used as a pointer.
- Tester 2's "Tactical fails at once afterwards" means bad state survives the failed battle in the engine. finish() copies the arena's objects and world back to the engine, and build_arena copies them in again. Check what a faulted battle leaves in host.ship / the objects / the world record.

## Next
- Get the testers' `openafu.log` from Discord. 0.2 logs the conversation lines and results right before "combat stopped". With that, the exact conversation and choice can be replayed. A save made just before the battle would reproduce it directly.
- Add a log line with the C++ call stack (or at least the routine) when ArenaFault is thrown, so any future report pinpoints the code (logging for problems that can't be reproduced).

## Tester's log (2026-12-14 evening)
- Fresh install on the Desktop; game copy picked: "CD image Star Trek - The Next Generation - A Final Unity (1994)(Spectrum HoloByte)[!].iso + STTNG.DIR made from STTNG.ZIP"; enhanced drawing (NVIDIA). New game, Tactical straight away: "combat begins" and "combat stopped: memory fc56007c outside the arena (write)" in the same 0.1 s.
- A fresh install with the reference CD image (empty save folder, new game built by OpenAFU, Tactical at once) does NOT fault. So it is not the save, the conversation, or enhanced drawing.
- Most likely cause: a different version of the game program. That CD has no STTNG.DIR, so it is a different pressing, and its STTNG.OVL comes from its own STTNGINS.ZIP. The native combat is the only part of the engine that loads the original program into the arena (build_arena -> relocate_le) and then reads and writes its globals at fixed addresses taken from the English 1.01a program (reference: Extracted/Install/STTNG.OVL, 2008455 bytes, sha256 65b54cd24a5588ed...). With another version those addresses hold other things, so the first pointers read are garbage. Nothing checks the version. The German release already showed that globals move between versions (the clock is 0x159554 in 1.01a, 0x158adc in German).
- To confirm: the size and SHA-256 of the tester's STTNG.OVL (or which version their CD is).
- Fix direction: (1) fingerprint the program when combat starts; log it, and for an unknown version show a clear message instead of a memory error; (2) real support: an address table that maps each supported version's globals to 1.01a's, built by comparing the two programs (needs that version's STTNG.OVL available locally, never in the repo).

## Cause found and fixed (2026-12-14, late)
- The tester's STTNG.OVL (1,999,939 bytes; code 0xd79ca, data 0x181230) is an earlier English release than 1.01a (2,008,455 bytes; code 0xd889a, data 0x1821b0). Its globals sit at other addresses (e.g. -36 bytes from 0x102c74 on, about -3,900 from 0x1594e8 on). The native combat used 1.01a's addresses, read junk as pointers and wrote to 0xfc56007c. The unchanged 0.2 source with that program gives exactly the tester's message; the earlier "no fault" runs all used 1.01a.
- Fix: src/game/space/program.cpp. At battle start the program is identified by its object sizes. 1.01a is used as is. The earlier release is rebuilt in 1.01a's layout from src/game/space/program_map_early.inc: its regions, the texts that moved differently, and every pointer translated. That table holds positions only and is made by tools/versions/program_map.py from the two programs, by pairing their address fixups. An unknown release stops combat with a plain message. The log names the release at the first battle ("combat: game program ...").
- Checked: the rebuilt image matches the real 1.01a at all 1,775 combat addresses except 3 (a typo fixed in 1.01a's text, "Gauraud" to "Gouraud"); only 488 data bytes differ in all. Headless runs with the tester's program: combat starts, Pentara's conversations come, a 160 s battle with no stop. 1.01a: unchanged ("combat: game program 1.01a").
- The tester's program is kept for tests at OpenAFU\_to_delete\issue3\STTNG-early.OVL (never in the repo).

## German CD and failed combat startup (issue #7, 2026-12-18)

The German OVL has 2,001,151 bytes, code size 0xd794a and data size 0x1816f0. Generate
`program_map_german.inc` with the command in its header. Like the earlier English map, it contains
only positions and lengths. Keep the OVL outside the repository.

Some German messages span multiple English slots. Use `m.literal(address)` for those strings.
The arena allocates them from the original German data before combat starts. The options screen reads its
key and action names through pointer tables: `CombatProgram::pointed` gives those pointers whole texts.
0x95298 names the ships' billboards `aboard`, `bboard`, `cboard` ... One German copy has only
`bboard.3dv` and `bboard.mtl`, so the host opens these for the others (all ten are equal in the English
release). The original waits for a key after its error message, so the battle seemed to stop on F1. Numeric globals and
other data still use `m.g(address)`. When adding another release, check the translated format
arguments and compare data fixups against 1.01a as well as testing a battle.

On 926ccee, rejecting a program before the arena existed led to a second exception in
`CombatHost::finish()` when it tried to read back the world and communications globals.
Only finish a session that completed `build_arena()`. To check the error path, change the code
size by one byte in a disposable test copy, then enter Tactical twice. Both attempts should report
the unknown version and return to room 0.

The supplied OVL reached Pentara's dialogue with local English assets in classic and enhanced modes.
The enhanced test started a new game, opened F1 and resumed the battle. The complete German CD
was unavailable.
