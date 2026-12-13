# Sweep report (2026-12-13)

Plan: `sweep-plan.md`. Day-to-day state, how to run the tools and the full findings table (F1–F27): `sweep-progress.md`.
All work is on branch `combat-playtest-fixes`, committed locally and never pushed. One extra local branch is described below. The two exes in `OpenAFU-game` were rebuilt from the last commit and replaced in place.

## What was covered
- **Phase 0, the tools:** all built and committed.
  - UNHANDLED reports, the thread guard and freeze watchdog, and the self-checks (AFU_CHECK).
  - The sweep driver (AFU_SWEEP) and the orchestrator `tools/sweep/sweep.py`.
  - The regression runner `regress.py` and the disruptor scene `scenes.py`.
  - `emu.py`, which runs the original in the emulator from any of our saves.
  - `triage.py`, which sorts findings.
- **World sweep, worlds 2–7, every screen with a picture file (tag p4).** On every screen:
  - every object: look, talk, use, get and walk-to with each member, and each carried item;
  - the communicator;
  - arrival at each entrance;
  - save and reload with the state compared.
  - Results are in `_to_delete\sweep\p1\p4\`; triage is in `_to_delete\sweep\p4-triage.txt`.
  - World 2 screens 2 and 21 and world 5 screen 11 have no picture files and were skipped.
- **Endings:**
  - The world 6 winning ending runs through screen 0xfe and the credits.
  - The losing ending on the ship (the plasma discharge, then the Admiral's log) was reached from slots 7 and 9 left idle.
- **Idle scenes:** every slot (1–9) and every F12 snapshot was left 120 game-seconds with the self-checks on.
- **Combat:** freezes only. Combat behaviour was not changed. f12-59 goes into combat, which runs and returns to the story.

## Fixes (one commit each, regression set after each)
| Commit | Fix |
|---|---|
| 8ce3878 | A screen result to world 0 clears the conversation speaker (0x2114dc was a stub). |
| b9ca7a7 | Advice: the advice file's first block is found as 0x3ce9a finds it. The crew had said "no recommendations"; checked in the emulator on f12-145. |
| 92ba994 | The advice timer doubles at normal difficulty with the full crew (0x3ccc4). Checked in the emulator at difficulty 0 and 1. |
| 0eca244 | **Freeze:** a screen change made a new sprite file bank. The panel portrait then ran another file's bytes and looped forever. The old build froze 4 times in 4, the fixed one 0 in 2. |
| 5d66c58 | Bridge talk request kind 8 gives a world with none the ship's number (0x616d9). It can't be reached from normal starts. |
| 4b02ba3 | A screen change keeps the away team's sprites, as 0xa2360 does. Checked in the emulator (a disruptor hit on arrival). |
| ea5f1da | The credits feed the freeze watchdog. Every ending had been reported as a freeze. |
| 4f8baac | A sound picture id that isn't in the table is ignored without a report, as the original ignores it (world 5's data uses 36). |
| cb910b9 | A screen change on the ship takes the original's ship branch (0xa139a). The losing endings had tried to load screen 0xfe as a room. |

Sweep-tool commits are not listed here (driver, reload comparison, flag matching); they don't change the game.

Regression baseline after the last fix:
- ctest passes 6 of 6.
- All 40 slot and snapshot pictures are identical.
- The disruptor scene is identical, except that its 1.5 s frame varies from run to run on the old build as well.

## Original bugs (behaviour of the 1995 game, left as it is)
- **F19:** On world 6 screen 11, "Captain Picard" (0x60b00) names transition object 0x60b05, which has no file.
  - Walking to it stops the original with "Cannot find transition object"; ours stops the same way.
  - In our runs that screen had no team and was only reached by the sweep's test jump.
- **F15:** The world 2 screen 4 drone script looks up object 0x2041a, which doesn't exist. The original prints "Couldn't load object" and goes on.
- **F21:** World 5 screen 1 asks for sound picture 36, which isn't in the table, so nothing plays.
- **F22:** On world 5 screen 10, after the Gatekeeper's "inappropriate answers" line, the data sets a reply that doesn't exist. The original logs "Bad ACTIONID".
- **F11, F23:** The advice state and the current crew member aren't saved. After a reload the original has advice -1 (period 60) and person 2. Ours now matches; both were checked in the emulator.

## For the maintainer
1. **Walk detour (F14).** 0x3e2a9 steps round lists 0x7c and 0xa0 only, while ours steps round every visible crew member, crew lying down included.
   - The change is ready on the local branch `sweep-detour-unverified` (1381b85) and is **not merged**.
   - I couldn't set up a walk past lying crew in either engine to check it (f12-254 has two lying members). A save where the team has to walk past a downed member would settle it.
2. **Combat requests 0xc–0xf (F2).** The bridge leaves these pending for the combat handler 0x76ca6. Ours clears them. Not changed, because of the rule against changing combat behaviour.
3. **The Unity Device beam scene from the regression set was never run.**
   - The save it was checked with isn't on this PC.
   - Commit 97f6ec0 describes the scene: mission 6 by shuttle, no transporter room.
   - A save on the ship just before mission 6 would let it run.
4. **Open, low priority (each needs a save that reaches it in play):**
   - **F10:** Picard's scale after a hit on a test-jump arrival.
   - **F12:** sprites from world 2 screen 4 drawn over screen 3 after a test jump.
   - **F16:** world 2 screen 14, an invisible walk that never ends.
   - **F17:** a "no react object" report from the phaser beamer on world 2 screen 9.
   - **F24:** off-team members gain flag 0x20 after a reload on world 6 screen 2.

## Not tested, and why
- **The ship side**: bridge hotspots, sensor records, astrogation to every place and autowarp code, the transporter for each mission and difficulty, engineering, holodeck, computer library, and the pause menu in every room.
  - The sweep driver only drives away screens. A bridge driver wasn't built in this run.
  - The losing endings and the combat start were reached from the ship.
- **Conversation branches:** the driver takes each menu's options in turn when the menu comes back, but doesn't fork the game at every choice.
- **Arrival by walking in:** this is covered only where a sweep step led through an exit. Arrival at each entrance came from the test jump.
- **Mission-start saves:** none on this PC apart from the maintainer's slots and snapshots.
- **Ship destroyed in combat, and crew all down:** not reached. Getting there needs combat or long fights, which this sweep didn't play.
- **Space combat:** only f12-59, checked for freezes.
- **Sound timing:** sound pictures play in real time even when the game runs fast. The driver now presses Esc after 20 s; long scripted scenes such as world 2 screen 20 still outlast a step.
