# Sweep progress (resume from here)

Plan: `sweep-plan.md`. Branch `combat-playtest-fixes`, local commits only, never pushed.

## How to run things
- Build: `"C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" --build ..\build-playtest --config Release --parallel` (cmake is not on PATH; from Git Bash do not pass `/m`, it becomes a path). ctest: same folder, `ctest.exe -C Release` in build-playtest.
- One headless run: `python tools/sweep/run.py NAME --limit 40 AFU_SAVE=... AFU_SHOTS=s:4000 ...` -> folder `OpenAFU\_to_delete\sweep\runs\NAME` (own exe copy, ini, log, save dir), SDL dummy, killed after the limit. Prints UNHANDLED / CHECK / FREEZE lines.
- Pictures: `python tools/sweep/bmp.py png X.bmp` (no Pillow; pip installs are not allowed), `bmp.py diff A.bmp B.bmp out.png`.

## Phase 0 (tools)
- [x] 0.1 Loud failures: `ConditionHost::report(where, details)`; ScriptHost writes `UNHANDLED where: details` once per case to openafu-away.log at once (`on_report`), keeps them in `unhandled`, F12 writes them to `save\f12-N.txt`. Sites: unknown result kind, unknown event type, alter / react with no object, unknown react target / kind, encounter (not implemented in the original either), bad trigger id, hail object without '@', unknown misc result, script stops (fatal / exceptions), object file missing, region not found, sound id out of table, phaser shooter without crew picture, advice without time, unconnected global reads, bridge communicate kinds with no handler, conversation log messages.
- [x] 0.2 Thread guard + watchdog: `ScriptRunner::on_runner_thread()`; a wait / box from another thread is skipped (box answers 0) and reported `UNHANDLED wait outside runner: <what>; <backtrace>`. `src/platform/watchdog.*`: FREEZE when no frame for 5 s or a script runs and the clock stops for 10 s, with both threads' stacks (Release now builds PDBs: /Zi, /DEBUG /OPT:REF /OPT:ICF, same code). AFU_FREEZE_EXIT=1 (run.py sets it) exits with 70 after FREEZE. Test hook AFU_TESTFREEZE=wait|main (both checked).
- [x] 0.3 Self-checks (AFU_CHECK=1): `ScriptHost::self_check()`, run from the main loop when no script runs or one waits for the player; `CHECK <rule>: <ids> (world w screen s)` once each. Rules: team member also in 0x78; current person (world +8) not in a non-empty team; a list holding an unloaded / stale object; an object's sprite handle not owned by it; crew on this screen (active team unless close-up - 0xa1c49 makes no pictures on a close-up -, crew lying here) with no or several pictures; action square (0x88) whose screen byte is another screen.
- Regression set: `python tools/sweep/regress.py TAG [--exe X] [--against OLDTAG]` (slots 0..9 + every F12 snapshot, 4 s, AFU_CHECK=1, screenshot diff). Baseline `base` = OpenAFU-game\openafu-away.exe as found on 2026-12-13; `p03` (tools only) identical in all 40 pictures.
- [x] 0.4 Sweep driver: AFU_SWEEP=<steps file> (steps listed in away_preview.cpp at "Sweep driver"): look/talk/use/get/walkto OBJ [WHO], useon ITEM OBJ [WHO], useself, walk X Y, select, answer N.., wait S, goto W S [E], click, rclick, key, objects, state FILE, save FILE, shot FILE, limit S, home, end. Steps run once nothing runs (no script, walk, box); lines are clicked away, choices / question boxes take the next answer (else 0) and are logged `SWEEP choice N options, picked k: | a | b`; a step that does not settle within the limit logs `SWEEP stuck` and ends the run. Use with AFU_SPEED=12. Orchestrator `tools/sweep/sweep.py screen SAVE W S` / `world SAVE W` / `summary` -> `_to_delete\sweep\p1\<tag>\w<W>s<S>\findings.txt` (arrival per entrance + 30 s timers + save/reload state compare; one run per object: every crew x look/talk/use/get/walkto + every item, `home` after each; kind-3 squares walked onto).

## Phase 1 (coverage)
(not started)

## Findings
| # | What | Status |
|---|------|--------|
| F1 | Bridge request kind 8 (talk on the ship): 0x616d9 sets world +0x24 = 0x5f when it is -1 before TalkSay; ours does not | open |
| F2 | Bridge requests kinds 0xc..0xf: 0x616d9 leaves them pending (no clear); ours clears them | open (low) |
| F4 | Advice file w%03da000.dat: the first block (advice 1) starts on line 1 with no '#'; 0x3ce9a tests every block's first line (atoi == n) including the first, ours only blocks after a '#' line. So advice 1 never gives a line (advise) nor a timer (advice_time_from_file) in any world. Seen: f12-145 (w7 s1), f12-848 (advice 0 in w3: check whether block 0 exists) | open |
| F3 | Advice timer 0x3ccc4: when world +0xe4 == 0 and difficulty (0x18955c) == 1 the time is doubled; ours never doubles | open |
