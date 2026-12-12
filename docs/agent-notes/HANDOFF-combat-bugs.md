# Handoff: bugs found in the first connected-combat playtest (2026-12-07)

(Copy of the claude.ai Project doc; this file is the copy in git. That doc lives in the Project's knowledge, not on disk or in git, which is why a search of the repository does not find it.)

Written for another agent picking up OpenAFU. Read this first, then the notes in docs/agent-notes: `combat-integration.md`, `combat-port-plan.md`, `away-input.md`, `game-flow.md`.

## 0. Rules from the owner (the maintainer), do not break

- Never push or publish to GitHub (or anywhere public) without the owner's express permission. Commit locally only. Nothing goes to players until it works properly.
- Display: windowed or borderless windowed only. No exclusive fullscreen.
- Investigate from evidence: log files, binaries, reproduction.
- Device folders cannot be deleted (device deletes fail): use new folder names for new test builds. In the container, do not `rm` /tmp folders; use fresh directories.
- Faithfulness rule: follow the original functions and original timings (the original code is the spec; we port the disassembly).

## 1. Where things stand

- Tactical combat (the 3D battle) is ported to native code in `src/game/space` and is connected into `openafu-away` (the main player exe). It runs on its own SDL thread (64 MB stack) and takes turns with the main loop through `CombatSession` (`src/platform/combat_screen.{h,cpp}`).
- Integration is in `src/platform/away_preview.cpp` (`start_combat`, `finish_combat`, `after_combat`, `bridge_events`).
- Latest test build for the maintainer: `OpenAFU\OpenAFU-test-2026-12-07\` (`openafu-away.exe`, `openafu.exe`, `openafu.ini`, `save\`, `openafu-away.log`). Built with mingw (`build-win`), stripped, copied with `device_commit_files` (needs `force:true` to overwrite).
- Last two fixes (not yet confirmed by the maintainer): (a) the encounter number from the script's combat request is stored in `host.ship->encounter` so the enemy spawns; (b) the DELEGATE slider is set when `[P] == 0`, as in the original (0x6b8c6).
- WARNING about the source: those fixes were committed in the repository of the Claude cloud session, not necessarily in the repository on the maintainer's PC. The other agent found the PC repo's latest commit is dated 2026-12-05 (`80fad2c`). The combat port work from 2026-12-06/07 may therefore be missing from it. Check this before anything else (see section 7).
- The maintainer's report after that build is the list below. It was written from his notes of one play session. Nothing below has been reproduced yet.

## 2. Bug list (as reported, then facts and leads)

### B1. Combat: the player ship's turn is too fast
Reported: the player ship turns too fast in combat.
- Likely a timing problem: the turn (rotation) rate is applied per combat frame, and the frame pace of the native loop is not the original's pace. The original paces by its timer tick and a frame limiter. Find where the original waits (host timer/tick reads in `host.cpp`, the combat main loop in `tactics.cpp` / `setup.cpp`; also how `CombatSession` yields a Frame and how often the main loop gives it a turn).
- Check: are we running combat frames uncapped, or once per SDL refresh (could be 60/144 Hz) instead of the original rate? Compare the clock value the game reads against real time. See `astro-timing.md` and `performance.md` for how time was handled elsewhere.
- Also check whether other speeds are off (weapon reload, enemy movement, shield recharge). If all are fast, it is the global tick or frame pace; if only the turn, it is a per-input step applied too many times per frame.

### B2. Cymkoe away mission, transporter room: strange option menus after tricorder use
Reported: on the first away mission (Cymkoe), in the transporter room, after using the tricorder on the cable and on the woman, unexpected option menus appear before the expected ones.
- Lead: the native away room (`src/game/away/room.cpp`, script bridge in `away_preview.cpp` `bridge_events`) probably shows script menus/requests that the original answers silently or shows in a different order. Log which script request kinds / menu ids appear at that moment. See `tricorder.md` and `away-input.md`.
- Read `openafu-away.log` for the event sequence. Compare with the original through the interpreter/harness (`interpreter-notes.md`) if it can reach that point.

### B3. Normal play needs two clicks
Reported: actions need two clicks. The first click only walks there; the second does the action.
- First click walks the character, the second does the action. The original (to be confirmed from `away-input.md`) walks to the hotspot and performs the action on arrival from one click.
- Leads: the pending action is dropped when the walk starts or ends, or the hit-test fails on the first click (e.g. it uses the cursor position after the character moved). Look at the click handler in `away_preview.cpp` and the room code. Test with `AFU_CLICK` and a single click.

### B4. Game froze after talking to the injured woman
Reported: the game froze after the conversation with the injured woman (an F12 snapshot was taken).
- Find what F12 does in our build (screenshot? debug dump? exit?). Check the log for what was pending at the end of the dialogue (conversation result, film, combat start, thread hand-off wait).
- Suspects: main loop waiting for a script result that never arrives after the conversation ends; the `CombatSession` hand-off (mutex/condition) blocked; a conversation result code the bridge does not handle. If the log shows nothing, add logging at the hand-off points and the end-of-conversation handler.
- Most serious bug: a hard freeze.

### B5. Warbird still shown on the viewscreen after it was destroyed and after warping
Reported: after the battle, the warbird was still on the viewscreen although it was destroyed, even after going to warp.
- Leads: the encounter number left in `host.ship->encounter` (0x167f8c in the arena) or the world record (0x2115b8) is not reset after combat; the "destroyed" result is not written back by `read_back` / `finish_combat`; the viewer picture is decided by the encounter value and nothing resets it on warp (`warp_out` / `autowarp_out` in `src/game/space/warp.cpp`).
- Follow the original at combat end (exit codes: 0 bridge, 9 engineering, 1 transporter, 10 holodeck, 0x104 autowarp, (n<<8)|0xfe end game) and what it writes into world/script state about the encounter. The encounter number is now set for request kinds 0xa/0xb/0x10/0x11; it needs a matching clear.

### B6. Beam-down sequence: doorway drawn in front of walking characters
Reported: in the beam-down sequence from the Enterprise, characters walking past the door look as if the doorway is drawn in front of them (possibly a drawing-order issue).
- Characters walking past the door should be in front of it (or the door frame's front part drawn after the characters). Look at how `SpriteBank` / the room draw list orders sprites and layers (`src/game/away/room.cpp`, `include/afu/away/room.h`) and compare with the original's depth rule (sprite Y or an explicit layer value in the room data, or a mask/second pass).

## 3. Suggested order of work

1. B4 (freeze) from the log.
2. B3 (two clicks).
3. B2 (extra menus), B6 (draw order).
4. B5 (Warbird after battle).
5. B1 (turn speed).

For each fix: reproduce with the harness where possible, fix, verify, commit locally, rebuild `build-win`, copy to a NEW test folder (e.g. `OpenAFU-test-2026-12-08`), and tell the maintainer in plain language what to look for.

## 4. Test hooks and tools

- `openafu-away`: `AFU_ENCOUNTER`, `AFU_COMBATCLICK="ms,x,y;..."`, `AFU_COMBATSHOTS="prefix:ms,..."`, `AFU_MONO`, `AFU_SAVE`, `AFU_CLICK`, `AFU_SHOT`.
- `afu-combat-host`: `AFU_BUILD`, `AFU_KEYS`, `AFU_CALL`, `AFU_FNPTRS`, `AFU_P75`, `AFU_DUMPPICS`, `AFU_CLICK`, `AFU_EVERY`.
- Harness limit: the start menu ignores scripted clicks, so play cannot start from a new game; load a save (`AFU_SAVE`, `savegame.0`).
- Builds: `build-sdl` (Linux, tests) and `build-win` (mingw, player exe).
- Gotchas: stale test binary after a rebuild (copy to a new location before running); BMP screenshots cannot be viewed directly, convert to PNG; the log message about `.\savegame\options.dat` missing is harmless.

## 5. Known unfinished items (not from this playtest)

- F1 combat options screen (0x97e30) is not ported; the log says "routine 97e30 not supplied".
- Shadow-harness checks of newly ported routines (buttons, warp, quit box) against the original are still to do.
- The other viewer conversation routine (0x6372c) is not ported.
- `combat-integration.md` does not yet mention the delegate and encounter fixes.

## 6. Where the maintainer's evidence is

- `OpenAFU\OpenAFU-test-2026-12-07\openafu-away.log` and `save\`.

## 7. First check for the next agent: is the combat work in the PC repository?

- Look for `src/game/space/arena.cpp`, `buttons.cpp`, `warp.cpp`, `src/platform/combat_screen.cpp` and `src/formats/le_image.cpp` in the PC repo. If they are missing, the combat port lives only in the Claude cloud session's repository. In that case ask the maintainer to open the original combat session (or ask Claude there to export the source tree as a bundle or zip into the OpenAFU folder) before starting on the bugs.

## 8. UPDATE 2026-12-08: the source is now in the PC repo

Checked: the PC repo (`OpenAFU-Source Code`, branch `main`, head 80fad2c) did NOT contain the combat work. It is now imported, locally only, as branch `combat-import/main` (head 4ade59d, 208 commits ahead of main; includes arena.cpp, combat_screen.cpp, le_image.cpp and the DELEGATE and encounter fixes). `main` is untouched and nothing was pushed. Work from that branch (for example `git checkout -b combat combat-import/main`). The bundle file `openafu-combat.bundle` sits in the same folder and can be ignored or kept as a backup. An empty leftover git lock was renamed to `.git/objects/stale-maintenance-lock`.

## 9. Supporting documents (all in git, docs/agent-notes/)

All 32 technical notes that existed in the claude.ai Project are copied here, so nothing the next agent needs lives only in the cloud. Start with: combat-integration.md, combat-port-plan.md, away-input.md, tricorder.md, game-flow.md, bridge.md, bridge-port.md, engineering.md, astrogation.md, astro-timing.md, performance.md, interpreter-notes.md, away-screen-native.md, away-screen-advice.md, pause-menu.md, films.md, sound.md, startup.md, native-migration.md, decompile-status.md, function-catalogue.md. Older/historical: plan.md, hybrid-engine-plan.md, core-decision.md, m1-first-screen.md, m3-engine-status.md, boot-probe.md, lifter-proof.md, existing-resources.md, 3d-acceleration.md, free-roam-findings.md, enhancement-ideas.md. Notes in the cloud Project are still the source if a note is updated there; the git copy is the working one from now on.
