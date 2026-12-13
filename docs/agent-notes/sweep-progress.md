# Sweep progress (resume from here)

Plan: `sweep-plan.md`. Branch `combat-playtest-fixes`, local commits only, never pushed.

## How to run things
- Build: `"C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" --build ..\build-playtest --config Release --parallel` (cmake is not on PATH; from Git Bash do not pass `/m`, it becomes a path). ctest: same folder, `ctest.exe -C Release` in build-playtest.
- One headless run: `python tools/sweep/run.py NAME --limit 40 AFU_SAVE=... AFU_SHOTS=s:4000 ...` -> folder `OpenAFU\_to_delete\sweep\runs\NAME` (own exe copy, ini, log, save dir), SDL dummy, killed after the limit. Prints UNHANDLED / CHECK / FREEZE lines.
- Pictures: `python tools/sweep/bmp.py png X.bmp` (no Pillow; pip installs are not allowed), `bmp.py diff A.bmp B.bmp out.png`.
- The original from one of our saves: `python tools/sweep/emu.py NAME SAVE --secs 10 --events="1000:x,2500:s,..." [--call "a92ee:o2@177;305:6:0:ffffffff:ffffffff:ffffffff"]` (events relative to the end of the load; `c:x:y` click, `r:x:y` right click, `x[:n]` AFU_CALL[n], `s` picture -> NAME.<ms>.png, `p:<decimal linear address>` logs a dword (linear = study address + 0x7ff0000), `w:<addr>:<v>` writes one; a negative time runs before the load, e.g. `-7500:w:...` to set the difficulty 0x18955c). Output `_to_delete\sweep\emu\runs\NAME\out.txt`. Talk = ObjectExecute(obj, 6, who, -1, -1, -1).
- Regression after every fix: `ctest`; `python tools/sweep/regress.py TAG --exe ..\build-playtest\src\platform\Release\openafu-away.exe --against PREV`; `python tools/sweep/scenes.py TAG --exe ... --against PREV` (disruptor scene: slot 9 backup + AFU_GOTO=2,10 + the plan's clicks; the 12.5 s picture on screen 9 has a pulsing floor that differs between runs of the same build). Tags so far: base, p03, r-2114dc, r-f4, r-f3, r-bank (scenes: p1, r-f4, r-f3, r-bank).
- The Unity Device beam scene: the save it was checked with is not identified (the session that fixed it is not on this PC). Not run; see the report.

## Phase 0 (tools)
- [x] 0.1 Loud failures: `ConditionHost::report(where, details)`; ScriptHost writes `UNHANDLED where: details` once per case to openafu-away.log at once (`on_report`), keeps them in `unhandled`, F12 writes them to `save\f12-N.txt`. Sites: unknown result kind, unknown event type, alter / react with no object, unknown react target / kind, encounter (not implemented in the original either), bad trigger id, hail object without '@', unknown misc result, script stops (fatal / exceptions), object file missing, region not found, sound id out of table, phaser shooter without crew picture, advice without time, unconnected global reads, bridge communicate kinds with no handler, conversation log messages.
- [x] 0.2 Thread guard + watchdog: `ScriptRunner::on_runner_thread()`; a wait / box from another thread is skipped (box answers 0) and reported `UNHANDLED wait outside runner: <what>; <backtrace>`. `src/platform/watchdog.*`: FREEZE when no frame for 5 s or a script runs and the clock stops for 10 s, with both threads' stacks (Release now builds PDBs: /Zi, /DEBUG /OPT:REF /OPT:ICF, same code). AFU_FREEZE_EXIT=1 (run.py sets it) exits with 70 after FREEZE. Test hook AFU_TESTFREEZE=wait|main (both checked).
- [x] 0.3 Self-checks (AFU_CHECK=1): `ScriptHost::self_check()`, run from the main loop when no script runs or one waits for the player; `CHECK <rule>: <ids> (world w screen s)` once each. Rules: team member also in 0x78; current person (world +8) not in a non-empty team; a list holding an unloaded / stale object; an object's sprite handle not owned by it; crew on this screen (active team unless close-up - 0xa1c49 makes no pictures on a close-up -, crew lying here) with no or several pictures; action square (0x88) whose screen byte is another screen.
- Regression set: `python tools/sweep/regress.py TAG [--exe X] [--against OLDTAG]` (slots 0..9 + every F12 snapshot, 4 s, AFU_CHECK=1, screenshot diff). Baseline `base` = OpenAFU-game\openafu-away.exe as found on 2026-12-13; `p03` (tools only) identical in all 40 pictures.
- [x] 0.4 Sweep driver: AFU_SWEEP=<steps file> (steps listed in away_preview.cpp at "Sweep driver"): look/talk/use/get/walkto OBJ [WHO], useon ITEM OBJ [WHO], useself, walk X Y, select, answer N.., wait S, goto W S [E], click, rclick, key, objects, state FILE, save FILE, shot FILE, limit S, home, end. Steps run once nothing runs (no script, walk, box); lines are clicked away, choices / question boxes take the next answer (else 0) and are logged `SWEEP choice N options, picked k: | a | b`; a step that does not settle within the limit logs `SWEEP stuck` and ends the run. Use with AFU_SPEED=12. Orchestrator `tools/sweep/sweep.py screen SAVE W S` / `world SAVE W` / `summary` -> `_to_delete\sweep\p1\<tag>\w<W>s<S>\findings.txt` (arrival per entrance + 30 s timers + save/reload state compare; one run per object: every crew x look/talk/use/get/walkto + every item, `home` after each; kind-3 squares walked onto).

## Phase 1 (coverage)
- World sweep running: `sweep.py world SAVE W --tag p2 --jobs 6` for w2 (slot 4), w3 (slot 1), w4 (f12-119), w5 (slot 2), w6 (slot 8), w7 (f12-145) with the frozen exe `_to_delete\sweep\exe\p2.exe` (SWEEP_EXE). Log `_to_delete\sweep\p2-world.log`, results `_to_delete\sweep\p1\p2\w<W>s<S>\`. About 8 min a screen; 74 screens (w2 has no picture for screens 2 and 21, w5 for 11: skipped, unreachable). If it stopped, rerun the same command: done screens (done.json) are skipped. Then `sweep.py summary --tag p2`.
- The first run (tag p1, exe p1.exe = 8ce3878) was stopped after w2 s1-s2: it found the stale-portrait freeze (fixed 0eca244) and runs that went back to the ship and waited on a line (driver fixed 1347cfd).
- Still to cover: arrival by walking in, conversation branches (fork on SWEEP choice), ship side, endings, mission-start saves, idle scenes, combat freezes.

## Findings
| # | What | Status |
|---|------|--------|
| F1 | Bridge request kind 8 (talk on the ship): 0x616d9 sets world +0x24 = 0x5f when it is -1 before TalkSay; ours does not | open |
| F2 | Bridge requests kinds 0xc..0xf: 0x616d9 leaves them pending (no clear); ours clears them | open (low) |
| F4 | Advice file: block 1 has no '#' before it; ours never found it (crew said "no recommendations") | fixed b9ca7a7, checked in the emulator (f12-145, Data's line) |
| F3 | Advice timer 0x3ccc4 doubles the time at difficulty 1 with +0xe4 == 0 | fixed 92ba994, checked in the emulator (0x20fdd0 at difficulty 0/1) |
| F5 | set_global_2114dc stub (screen result to world 0 leaves the speaker) | fixed 8ce3878 |
| F6 | FREEZE: a screen change made a new sprite bank; the panel portrait kept old file numbers and ran another file's bytes (zero-length block, endless loop in sprite::step) | fixed 0eca244 (the old commit froze 4/4, with the fix 0/2) |
| F7 | `UNHANDLED react result: no react object (target kind 1, object -1) in 0x20a06` on arriving at w2 s10 by AFU_GOTO (both builds) | open: check whether a real arrival does it |
| F8 | w5 s9 reload: stasis field 0x50910 x 508 before save, 509 after | open (low) |
| F9 | Silent conversation 5,17,11 talking to Aelont (slot 2) | open: compare with the original |
| - | advice 0 on w3 s3 (f12-848): w003a000.dat starts with block 0 on line 1, the F4 case | fixed by b9ca7a7 (no report in r-f4) |
