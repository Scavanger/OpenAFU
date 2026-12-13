# Sweep progress (resume from here)

Plan: `sweep-plan.md`. Branch `combat-playtest-fixes`, local commits only, never pushed.

## How to run things
- Build: `"C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" --build ..\build-playtest --config Release --parallel` (cmake is not on PATH; from Git Bash do not pass `/m`, it becomes a path). ctest: same folder, `ctest.exe -C Release` in build-playtest.
- One headless run: `python tools/sweep/run.py NAME --limit 40 AFU_SAVE=... AFU_SHOTS=s:4000 ...` -> folder `OpenAFU\_to_delete\sweep\runs\NAME` (own exe copy, ini, log, save dir), SDL dummy, killed after the limit. Prints UNHANDLED / CHECK / FREEZE lines.
- Pictures: `python tools/sweep/bmp.py png X.bmp` (no Pillow; pip installs are not allowed), `bmp.py diff A.bmp B.bmp out.png`.
- The original from one of our saves: `python tools/sweep/emu.py NAME SAVE --secs 10 --events="1000:x,2500:s,..." [--call "a92ee:o2@177;305:6:0:ffffffff:ffffffff:ffffffff"]` (events relative to the end of the load; `c:x:y` click, `r:x:y` right click, `x[:n]` AFU_CALL[n], `s` picture -> NAME.<ms>.png, `p:<decimal linear address>` logs a dword (linear = study address + 0x7ff0000), `w:<addr>:<v>` writes one; a negative time runs before the load, e.g. `-7500:w:...` to set the difficulty 0x18955c). Output `_to_delete\sweep\emu\runs\NAME\out.txt`. Talk = ObjectExecute(obj, 6, who, -1, -1, -1).
- Regression after every fix: `ctest`; `python tools/sweep/regress.py TAG --exe ..\build-playtest\src\platform\Release\openafu-away.exe --against PREV`; `python tools/sweep/scenes.py TAG --exe ... --against PREV` (disruptor scene: slot 9 backup + AFU_GOTO=2,10 + the plan's clicks; the 12.5 s picture on screen 9 has a pulsing floor that differs between runs of the same build). Tags so far: base, p03, r-2114dc, r-f4, r-f3, r-bank, r-f1, r-team2 (scenes: p1, r-f4, r-f3, r-bank, r-f1, r-team2; the scene changed at 4b02ba3: Picard is now hit on the AFU_GOTO arrival, as in the original).
- The Unity Device beam scene: the save it was checked with is not identified (the session that fixed it is not on this PC). Not run; see the report.

## Phase 0 (tools)
- [x] 0.1 Loud failures: `ConditionHost::report(where, details)`; ScriptHost writes `UNHANDLED where: details` once per case to openafu-away.log at once (`on_report`), keeps them in `unhandled`, F12 writes them to `save\f12-N.txt`. Sites: unknown result kind, unknown event type, alter / react with no object, unknown react target / kind, encounter (not implemented in the original either), bad trigger id, hail object without '@', unknown misc result, script stops (fatal / exceptions), object file missing, region not found, sound id out of table, phaser shooter without crew picture, advice without time, unconnected global reads, bridge communicate kinds with no handler, conversation log messages.
- [x] 0.2 Thread guard + watchdog: `ScriptRunner::on_runner_thread()`; a wait / box from another thread is skipped (box answers 0) and reported `UNHANDLED wait outside runner: <what>; <backtrace>`. `src/platform/watchdog.*`: FREEZE when no frame for 5 s or a script runs and the clock stops for 10 s, with both threads' stacks (Release now builds PDBs: /Zi, /DEBUG /OPT:REF /OPT:ICF, same code). AFU_FREEZE_EXIT=1 (run.py sets it) exits with 70 after FREEZE. Test hook AFU_TESTFREEZE=wait|main (both checked).
- [x] 0.3 Self-checks (AFU_CHECK=1): `ScriptHost::self_check()`, run from the main loop when no script runs or one waits for the player; `CHECK <rule>: <ids> (world w screen s)` once each. Rules: team member also in 0x78; current person (world +8) not in a non-empty team; a list holding an unloaded / stale object; an object's sprite handle not owned by it; crew on this screen (active team unless close-up - 0xa1c49 makes no pictures on a close-up -, crew lying here) with no or several pictures; action square (0x88) whose screen byte is another screen.
- Regression set: `python tools/sweep/regress.py TAG [--exe X] [--against OLDTAG]` (slots 0..9 + every F12 snapshot, 4 s, AFU_CHECK=1, screenshot diff). Baseline `base` = OpenAFU-game\openafu-away.exe as found on 2026-12-13; `p03` (tools only) identical in all 40 pictures.
- [x] 0.4 Sweep driver: AFU_SWEEP=<steps file> (steps listed in away_preview.cpp at "Sweep driver"): look/talk/use/get/walkto OBJ [WHO], useon ITEM OBJ [WHO], useself, walk X Y, select, answer N.., wait S, goto W S [E], click, rclick, key, objects, state FILE, save FILE, shot FILE, limit S, home, end. Steps run once nothing runs (no script, walk, box); lines are clicked away, choices / question boxes take the next answer (else 0) and are logged `SWEEP choice N options, picked k: | a | b`; a step that does not settle within the limit logs `SWEEP stuck` and ends the run. Use with AFU_SPEED=12. Orchestrator `tools/sweep/sweep.py screen SAVE W S` / `world SAVE W` / `summary` -> `_to_delete\sweep\p1\<tag>\w<W>s<S>\findings.txt` (arrival per entrance + 30 s timers + save/reload state compare; one run per object: every crew x look/talk/use/get/walkto + every item, `home` after each; kind-3 squares walked onto).

## Phase 1 (coverage)
- World sweep running: `sweep.py world SAVE W --tag p4 --jobs 6` for w2 (slot 4), w3 (slot 1), w4 (f12-119), w5 (slot 2), w6 (slot 8), w7 (f12-145) with the frozen exe `_to_delete\sweep\exe\p4.exe` (SWEEP_EXE, = b89fed9). Log `_to_delete\sweep\p4-world.log`, results `_to_delete\sweep\p1\p4\w<W>s<S>\`. About 8 min a screen; 74 screens (w2 has no picture for screens 2 and 21, w5 for 11: skipped, unreachable). If it stopped, rerun the same command: done screens (done.json) are skipped. p4 finished (all worlds 2-7). Then `sweep.py summary --tag p4` and `triage.py p4` (reachable objects first, controllers after). (Runs p2 and p3 were stopped to pick up fixes: team sprites 4b02ba3, driver b89fed9.)
- The first run (tag p1, exe p1.exe = 8ce3878) was stopped after w2 s1-s2: it found the stale-portrait freeze (fixed 0eca244) and runs that went back to the ship and waited on a line (driver fixed 1347cfd).
- Idle scenes: every slot and F12 snapshot left 120 s (`_to_delete\sweep\idle.log`): F26, F27, nothing else.
- Still to cover: arrival by walking in, conversation branches (fork on SWEEP choice), ship side, endings, mission-start saves, idle scenes, combat freezes.

## Findings
| # | What | Status |
|---|------|--------|
| F1 | Bridge request kind 8: 0x616d9 sets world +0x24 = 0x5f when it is -1 | fixed 5d66c58 (unreachable: every game starts from savegame.0 with 0x5f) |
| F2 | Bridge requests kinds 0xc..0xf: 0x616d9 leaves them pending (no clear); ours clears them | see the analysis row below |
| F4 | Advice file: block 1 has no '#' before it; ours never found it (crew said "no recommendations") | fixed b9ca7a7, checked in the emulator (f12-145, Data's line) |
| F3 | Advice timer 0x3ccc4 doubles the time at difficulty 1 with +0xe4 == 0 | fixed 92ba994, checked in the emulator (0x20fdd0 at difficulty 0/1) |
| F5 | set_global_2114dc stub (screen result to world 0 leaves the speaker) | fixed 8ce3878 |
| F6 | FREEZE: a screen change made a new sprite bank; the panel portrait kept old file numbers and ran another file's bytes (zero-length block, endless loop in sprite::step) | fixed 0eca244 (the old commit froze 4/4, with the fix 0/2) |
| F7 | Set-up use of a disruptor square on arrival found no picture for Picard: ours dropped the team's sprites at a screen change, 0xa2360 keeps them | fixed 4b02ba3, checked in the emulator (0xa139a(10,0) from the slot 9 backup: Picard hit, stays at his old place) |
| F10 | After F7's arrival (w2 s13 -> s10 by AFU_GOTO) ours draws the hit Picard at full size at his old place, the original small; after the team goes to s9 and back he is not drawn (his object still says screen 13) | open (only seen with the test jump) |
| F11 | Advice number and period are not in the save: after a reload the original has advice -1, period 60 (checked in the emulator with our w2 s1 save); ours the same | original behaviour, for the maintainer |
| F9 | Silent conversation 5,17,11 on talking to Aelont (0x5090a) in slot 2 | not reachable: a click there finds the stasis field (0x50910), and both engines say Riker's "I don't think that's such a good idea" (emulator, slot 2) |
| F12 | w2 s4 by the test jump (entrance 0): its start-up moves to s3 with entrance -62; ours then draws s4's sprites (the pod, stray pixels top left) over s3. A save made there and reloaded lacks a small object the original draws at about (185,250) | open, low: real walk-ins to s4 (entrances 3 and 64) do not jump; the emulator stops on a direct 0xa139a(4,0) from slot 4, so not compared |
| F13 | Sweep "stuck" and "no react object" on objects with no picture and no square (Firefight 0x2070e, 8-d 0x20812, 0x20906): set-up controllers a player cannot click | test artifacts (the scripts run on until the driver's limit, or name objects of other screens) |
| F14 | Walk detour (0x3e2a9) steps round lists 0x7c and 0xa0 only; ours round every visible crew member, so crew lying down too | change made on local branch sweep-detour-unverified (1381b85), not merged: no walk past lying crew could be made in either engine to check it (f12-254) |
| F15 | w2 s4 drone (0x2040b) use: "no file o_02041a.bst" | original data: there is no object 0x2041a; 0xa7a3b prints "Couldn't load object" and returns none, as ours |
| F16 | w2 s14 (only reached by the test jump, a close-up of the gun): "get gun" leaves an invisible walk that never ends | open, low: no way into s14 found in play |
| F17 | w2 s9: using "oops" (0x20912) logs "no react object" from the phaser beamer 0x20906 (named object 0x20908, Optimator One) | open, low: the original logs the same message when its object is missing; not compared |
| F18 | w2 s20: every run "stuck" in a long timer scene (escort: footsteps 533, transporter 525, acid 529 sound pictures) | not a freeze: the scene keeps going; sound pictures play in real time whatever AFU_SPEED is, so it outlasts the 90 s step limit. The driver now presses Esc after 20 s busy (after p4) |
| F19 | w6 s11: "Captain Picard" 0x60b00 has transition 0x60b05, which has no file: walking to it stops the game ("Cannot find transition object" in the original's event code; ours throws the same) | original data fault, for the maintainer: s11 has no team and was only reached by the test jump |
| F20 | Every ending (w6 s10/s16 -> screen 0xfe) reported FREEZE | not a freeze: the credits' own frame loop did not feed the watchdog; fixed ea5f1da (checked: the w6 s10 ending from slot 8 plays the credits through) |
| F21 | w5 s1: sound picture id 36 reported (not in 500..559) | original data; 0xa471b -> 0x23b58 ignores it as ours does; report removed 4f8baac |
| F22 | w5 s10: "Bad ACTIONID" (a set-state on a reply that does not exist, after the Gatekeeper's "Your answers are inappropriate") | original data; the message is the original's own log |
| F23 | Reload w2 s10: current member 6 -> 2 | original behaviour: the emulator gives person 2 (world +8) after loading the same save |
| F24 | Reload w6 s2: off-team Data, Worf, Butler gain flag 0x20 | open, low: not compared (no picture to find them by in the emulator) |
| F25 | Reload position differences on w3 s2/s4/s16, w5 s6, w6 s4 (and F8, w5 s9) | wandering creatures and animated objects: their place changes with time, not a reload fault |
| F26 | Losing endings on the ship (slots 7 and 9 idle: plasma discharge, Admiral's log): "screen change: screen not found" | fixed cb910b9: the original's 0xa139a takes its ship branch on the ship too; ours tried to load screen 0xfe |
| F27 | f12-59 idle: space combat starts and the sweep's wait never ends | not a freeze: without the driver combat runs and the story continues (21 s); the driver's wait counts the away clock, which combat does not move |
| F2 | (analysis) kinds 0xc..0xf are combat requests that 0x76ca6 (space combat) handles; the bridge leaves them pending for it | not changed (combat behaviour is out of scope): for the maintainer |
| F8 | w5 s9 reload: stasis field 0x50910 x 508 before save, 509 after | open (low) |
| F9 | Silent conversation 5,17,11 talking to Aelont (slot 2) | open: compare with the original |
| - | advice 0 on w3 s3 (f12-848): w003a000.dat starts with block 0 on line 1, the F4 case | fixed by b9ca7a7 (no report in r-f4) |

# Part 2 (sweep-plan-2.md), started 2026-12-13

## Tools added
- Driver steps (away_preview.cpp "Sweep driver"): `pick N` (row N of an open bridge menu; each menu logs `SWEEP bmenu kind K, N options: ...` when it opens), `dclick X Y` (two clicks on one clock: the transporter's double click is 0x7d clock), `press/move/release X Y` (drags: transporter sliders, kit, engineering bars), `autowarp SECTOR SYSTEM PLANET KIND PLACE [SPEED]` (a script autowarp to any place; speed in hundredths, 900 = warp 9). After a beam-down the run goes on for AFU_SWEEP_AFTER seconds (lines answered) and AFU_SWEEP_AFTERSAVE=file saves there.
- With AFU_SPEED > 1 the transporter's "ready" voice wait counts the game clock (voices play in real time; tests only).
- `tools/sweep/ship.py bridge|rooms|transporter|warp SAVE --tag s1` -> `_to_delete\sweep\p2\s1\<group>-<save>\` (findings.txt, one log + pictures per run). Transporter mission-start saves -> `_to_delete\sweep\saves\m<M>d<D>.sav`.
- `tools/sweep/fork.py p4|one|list|summary --tag s1`: conversation branches (re-run per option at every choice, breadth first, --depth 6 --runs 40) -> `p2\s1\fork\<name>\tree.json`.
- `bmp.py sheet OUT.png A.bmp B.bmp ...` (half-size contact sheet). scenes.py has the b2 scene (its 20 s and 24 s pictures vary between runs of one build: the beam).
- Frozen exe for part 2 runs: `_to_delete\sweep\exe\q1.exe` (= 16d7b58), use `SWEEP_EXE`.
- Regression tag after part 2 start: q0 (HEAD ef573ff: 40 pictures identical to r-ship; disruptor 1.5 s varies as before).

## Coverage
- [x] Worlds: the data has away worlds 2-7 only (sl002..sl007.scr). w_00 = crew objects (no screens), w_10 = the 40 space scenes (combat, free-roam-findings.md), w_5f = the ship. No world 1, 8 or 9: item 1 needs nothing more. Missions 2-7 -> worlds 2-7, mission 8 -> world 5 (ScreenLoadWorld), missions 1 and 9 -> no world (F28).
- [x] Ship side, transporter (s2 with q2, s3 with q3 for m1/m4): missions 2-8 beam down at d0/d1/d2 (m8 -> world 5, m6 = the shuttle, no beam); m1 d0/d1 no locations (endless sweep, as the original); m1 d2 and m9 d2 FATAL (F28). Earlier m1d2/m4d0 cross-wiring was our parallel runs sharing one temp file (fixed 92f0525).
- [x] Ship side, bridge (s2, q2): slots 6, 0, 7, u2.sav, fix.sav: hotspots, crew talk menus, comms, viewscreen, pause open/close: no findings. Slot 0 tactical: DELEGATE on, Worf destroys the opening Garidian ship in ~19 s -> ending 9 (story ending "destroyed a ship containing political fugitives"; not compared in the emulator). Slot 7/u2: an ending with entrance 1 from a crew choice (bridge 0xfe path).
- [x] Ship side, rooms (s2, slot 6): computer pages 0-9 + astro/tactical, holodeck films 0-6 + scroll, engineering + tactical, astrogation buttons/computer/engineering, pause save+load: no findings.
- [x] Ship side, warp (s2): 23 codes + 64 charted places: 86 engage (long trips still under way at the run's end), code 8 refused (already there). No flags.
- [x] Pause menu save/load (s3/s4): bridge saves and loads; other ship rooms have no pause menu in the original (F30, fixed f7fcb35).
- [x] Conversation branches (fork.py p4, s2): 18 starts, 9 complete trees, the rest at the 40-run limit; no new findings (w5 s10 = F22 on every branch; the magic wand's jump to w2 s0x14 outlasts a step, known).
- [x] Walking in (from part 1's p4 logs: _to_delete\sweep\walkins-p4.txt): 181 walk-in screen changes, 91 distinct from->to, 75 of 141 entrances reached by walking; no flags but F21. The other 66 entrances are only reached by scripts, beam-down or the test jump.
- [x] Open items: F10, F12, F16 test-jump only; F17 and F24 original behaviour; F14 still unverified (see table).
- [x] Failure paths: whole team down fixed (F29); ship destroyed by story choice (Data "make it so", slot 6) and by delegate combat (slot 0, ending 9) reached; winning ending (w6 s16 entrance 3) still plays the credits.

## Findings (part 2)
| # | What | Status |
|---|------|--------|
| F28 | Transporter with mission 1 or 9 (test hook AFU_MISSION) in list mode: the lever beams down to a world that does not exist; ours exited with code 1 silently | original does the same (0x6a559 sets 0x210a40 for every mission but -1/0, 0x67e6e gives 0xb, ScreenLoadWorld fails, fatal error). Ours now logs FATAL and says so (3216d23). Every ship save has mission -1; scripts set 2..8: not reachable in play unless a script gives mission 1/9 |
| F29 | Whole away team down (slot 9 backup, w2 s10, La Forge falls): ours went back to the bridge and the story carried on (trigger 34) | original ends the game: 0x1319a gets world +0x20 = 0xfe from the away loop and calls 0x146b8(entrance 2) -> Admiral's log, inquiry into the loss of Starfleet personnel (emulator run alldown3). Fixed e71bc71: the beam-up keeps the entrance with the 0xfe room and the ship session ends the game before any bridge trigger. Checked: same log in ours; w6 ending still runs the credits; regression q3 = q0 |
| F10/F12/F16 | (part 1) | test jump only: the real walk-ins to w2 s10 draw the team normally; w2 s14 has no real way in; s3->s4 / s5->s4 do not jump |
| F17 | (part 1) | original behaviour: react with a named target needs sprite kind 1; same log, returns 0 |
| F24 | (part 1) | original behaviour: emulator from b2.sav lists +0x74 = 5,1,3,6,7,4,8 (flags 0x24), +0x78 = 0 (screen 3), +0x7c = 2 (screen 2); ours the same |
| F14 | (part 1) | still unverified: the disruptor scene cannot keep a body lying (the hit member is taken away; another walking in is hit too). Branch sweep-detour-unverified not merged |
| F30 | Esc opened the pause menu in every ship room (engineering, astrogation, computer, holodeck, transporter) | original: only the bridge (0x60fac) and away screens (0x38fbd) call 0x1200d; all five rooms checked in the emulator from slot 6 ignore Esc. Fixed f7fcb35; regression q5 = q0 |

Part 2 finished: report in sweep-report-2.md. Game folder exes updated from f7fcb35.
