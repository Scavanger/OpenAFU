# Automated sweep of the native engine (openafu-away): plan for an unattended run

Written 2026-12-13 for a long unattended Claude Code run on the maintainer's PC. Read this whole file first, then `docs/agent-notes/screen-change.md`, `porting-audit.md`, `away-screen-native.md`, `chodak-transporter.md`.

## Goal
Find and fix, at the root, every place where openafu-away does not behave like the original game, without a human playing. The maintainer finished the game once along one path. Everything else (other choices, other orders, failure paths, other difficulties, loads at odd moments) has never run. Bugs found by hand so far fall into four classes; the sweep must catch all four:
1. Steps done in a different order than the original (screen-change order, room set-up before team placement).
2. A value read from the wrong place (the viewscreen reading the sector instead of the system).
3. A script request quietly dropped (communicate kind 7 with object -1 was skipped; the scene stalled).
4. Code that runs scripts outside the script thread and freezes when they wait (trigger squares at load).

## Rules (the owner's)
- Never publish to public GitHub without the owner's express permission. Commit locally on branch `combat-playtest-fixes`. Never push.
- All work has to be saved locally.
- Keep a single copy of the current game build, not one folder per build. Update `OpenAFU-game\openafu-away.exe` and `openafu.exe` in place; scratch binaries go in `OpenAFU\_to_delete\` or a temp folder.
- Fix the root cause of every bug, never patch over it: every bug may mean the same thing is broken elsewhere. Every fix comes from the original's code (decompile / disassembly), and when it changes what a player sees, from a run of the original in the emulator. A code reading alone is not proof: on 2026-12-13 a reading said lying crew are hidden on return; the emulator showed they are not.
- If the original itself is wrong (a real bug in the 1995 game), do not change behaviour silently: record it under "Original bugs" in the report for the maintainer to decide.
- Keep token use reasonable: batch runs, read logs with grep, do not dump big files into context.

## Environment (the maintainer's PC)
- Repo: `OpenAFU\OpenAFU-Source Code`. Build: Visual Studio 2022 tree at `..\build-playtest` (`cmake --build ..\build-playtest --config Release`); binaries in `build-playtest\src\platform\Release\` (openafu-away.exe, openafu.exe) and `build-playtest\tests\Release\` (ctest: 6 suites must pass). Targets also include afu-dos-run (the original under emulation, headless), afu-away-script, afu-away-room.
- Game data: `OpenAFU\Extracted\Game`, `Files`, `Install` (`openafu.ini` lines `data=...`). Saves: `OpenAFU-game\save\savegame\savegame.0..9` (the maintainer's; read-only for you except slot backups), F12 snapshots `OpenAFU-game\save\f12-*.sav`.
- Original code: `OpenAFU\Study\decomp\sttng-readable\<addr>.c` (Ghidra, readable), `Study\build\sttng_code.bin` (objdump `-b binary -m i386 --adjust-vma=0xfff8`). Emulator addresses = study address + 0x7ff0000. Ghidra writes `*(int *)(p + N) >> 0x10` for the short at N+2: check the disassembly when an offset matters.
- Headless runs: `SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy`. Run every game process under a hard time limit and kill it if it does not exit: a frozen run ignores a polite stop.

## Test hooks that exist (openafu-away, environment variables)
AFU_SAVE (load a save or F12 snapshot), AFU_SAVEINFO, AFU_GOTO=world,screen[,entrance], AFU_CLICK="ms,x,y;..." (x+1000 move only, +2000 right click, +3000 key, +4000 press, +5000 release), AFU_SHOTS="prefix:ms,ms..." (exits after the last), AFU_SAVEAT="ms,path" (runner idle, before the last shot), AFU_TRACE, AFU_SPRTRACE, AFU_AUTOWARP="code,speed", AFU_MISSION="mission,screen", AFU_FX, AFU_WATCHOBJ / AFU_WATCHSTEP. The log `openafu-away.log` (next to the exe, or the run folder) has every script result, conversation line, screen change and walk arrival. Panel coordinates (640x480): hand (167,446), walk (167,470), portrait (75,445).
The original: `afu-dos-run STTNG.OVL <dir> <secs> <prefix> <GameDir>` with AFU_GAME=<Files>, AFU_LOAD=<state>, AFU_EVENTS="ms:m:x:y:buttons,ms:k:1,ms:shot,..." (events in time order), AFU_PROBE="addr,addr" (logs each call with stack args), AFU_CALL. Our savegame files load in the original: put one in the emulator's `savegame\savegame.9` and load slot 9 from a saved state at the load menu (on the device VM this was `b.25000.state` with Esc at 25300 and clicks (205,265), (200,236), (205,265)); make an equivalent state on the PC first.

## Phase 0: tooling (build these first, commit each)
1. **Loud failures.** Every place the native host ignores, drops or cannot do something a script asks: unknown result kind, object not found, `return` on a null object, "not native yet" notices, unhandled communicate kinds, missing files, choices with no handler. Log one line `UNHANDLED <where>: <details>` (once per distinct case) and list them in the F12 snapshot. Grep the code for early returns in `script_host.cpp`, `away_preview.cpp`, `src/game/script/*.cpp`.
2. **Thread guard.** A wait (`wait_frame`, `wait_clock`, sound waits) called outside the script runner thread must log `UNHANDLED wait outside runner` with a backtrace and skip the wait, instead of freezing. Also a watchdog: the runner busy and the game clock not moving for 10 s, or the main loop not finishing a frame for 5 s, logs `FREEZE` and dumps the trace.
3. **Self-checks** every tick in sweep mode (AFU_CHECK=1): each team member (list 0x7c) is not also in 0x78; current person (world +8) is in the team or the team is empty; every crew member on this screen has exactly one actor; every object's sprite handle points at an actor owned by it; no list holds an unloaded object; action squares (0x88) are on this screen. Log `CHECK <rule>: <ids>` once per distinct failure.
4. **Sweep driver** (new hook, e.g. AFU_SWEEP=<script file>): runs a list of steps without real time where possible: load save, goto screen+entrance, for an object: run event N with crew member C and item I (look, use, talk, get, walk, tricorder 0x7001, phaser 0x7003 and every carried item), answer menus by index, advance speech boxes, let timers run T seconds, save. Write one log per step. Fork for menus: re-run from the same save once per option.

## Phase 1: coverage sweep (ours alone)
- Gather every reachable start point: the maintainer's saves (slots 1..9 cover all missions), F12 snapshots, plus a save made at every mission start (beam-down) and at the bridge between missions.
- For every world 1..9 and every screen in its screen list (sl%03d.scr / w_XXscrn.bst), every entrance: arrive (AFU_GOTO from a save of that world, and also by walking in where possible), run every object's events with every crew member and every item, let 30 s of timers run, walk onto every action square, try every exit. Then save, reload the save, and check that the state is the same (team, lists, regions, object states).
- Every conversation file (w<world>c<n>.bst): every situation, every choice branch (fork), with each crew member who can speak.
- Ship side: every bridge hotspot, comms, every sensor record, astrogation to every charted place and every script autowarp code (table 0x159f38), transporter with each mission at each difficulty (0, 1, 2), engineering pages, holodeck films, the computer library, pause menu save/load in every room.
- Endings and failures: crew all down, ship destroyed (if reachable without combat), every `0xfe` ending (credits paths).
- Record every UNHANDLED, CHECK, FREEZE, crash, and every scene where the runner went idle with a pending script request or nothing happens for 60 s.

## Phase 2: triage and fix (one finding at a time)
For each finding: reproduce headless; find the original code path (decompile + disassembly); if the behaviour seen differs, run the same situation in the emulator from the same save; fix the root cause in the port; re-run the finding; then the regression set. Commit with a message that says what the original does, what ours did, and how it was checked. Update the matching agent note. Do not batch unrelated fixes in one commit.
Regression set after every fix: ctest; then load each of the maintainer's slots 1..9 and the F12 snapshots, 4 s each, and compare screenshots with the previous build (identical, or explain every difference); the disruptor fall and return on world 2 screen 10 (slot 9 backup `savegame.9.before-unity-fix`, clicks 2000:(123,319), 9000:(15,330), 14000:(630,330)); Picard's beam into the Unity Device (see screen-change.md).

## Known open items (from earlier sessions; confirm against the original before fixing)
- Walk detour steers around stunned crew; the original only around lists 0x7c and 0xa0.
- Screen change with entrance -1 when neither screen is a close-up: the original keeps the background (not ported).
- A failed screen change leaves a half-changed state; the original stops with a fatal error.
- Sprite flag 0x08 (0x329bc) not drawn by ours (nothing sets it so far).
- Viewscreen in orbit: the original picks VWGENPT0/1 at random and tints it from the planet's colours (0x5f5b1); ours always VWGENPT0 untinted.
- A new game without savegame.0 cannot be built natively yet (save block 7).
- Space combat belongs to the combat work (HANDOFF-combat-bugs.md); sweep it only for freezes and unhandled requests, do not change combat behaviour.

## Progress, resuming and the end
- Keep `docs/agent-notes/sweep-progress.md` up to date after every step: what is covered (world/screen/entrance/object/event, conversations, ship rooms), findings with status (open / fixed in <commit> / original behaviour / needs the maintainer). Commit it with each fix. A new session must be able to resume from it.
- Stop only when every item of Phase 1 is covered and every finding is fixed, shown to be original behaviour, or written up for the maintainer. Then write `docs/agent-notes/sweep-report.md`: what was covered, every fix (commit, one line each), original bugs found, items that need the maintainer, and anything that could not be tested and why. Rebuild and update the two exes in OpenAFU-game.
