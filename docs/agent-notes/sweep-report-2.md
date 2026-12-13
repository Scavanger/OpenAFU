# Sweep report, part 2 (2026-12-13)

Part 2 of the sweep (sweep-plan-2.md). Every fix below comes from the original's code and was checked by running the original in the emulator. All work is committed locally on `combat-playtest-fixes`. Nothing was pushed.

Detailed notes, tools and the full findings table: `sweep-progress.md`, section "Part 2".

## What was covered

- **Before starting.** The Unity Device beam scene (b2.sav) is in `scenes.py` and the regression set. Picard beams in standing.
- **1. Worlds.** The data has away worlds 2 to 7 only (sl002..sl007). There is no world 1, 8 or 9 to sweep:
  - Missions 2 to 7 go to worlds 2 to 7, and mission 8 goes to world 5.
  - Missions 1 and 9 have no world (F28).
- **2. Ship side.** New driver steps and `tools/sweep/ship.py`. Runs are in `_to_delete\sweep\p2\s2`, `s3` and `s4`.
  - **Bridge:** slots 6, 0 and 7, u2.sav and fix.sav. Covered: every hotspot, the crew talk menus, comms, the viewscreen, the sensor rows, the lift menu and pause open/close.
  - **Transporter:** missions 1 to 9 at difficulty 0 to 2.
    - Missions 2 to 8 beam down at every difficulty. Mission 6 is the shuttle, with no beam.
    - Mission 1 at difficulty 0 and 1 has no beam-down locations, so the transporter sweeps without end, as in the original.
    - Mission 1 at difficulty 2 and mission 9 at difficulty 2 stop with a fatal error, as in the original (F28).
    - The beam-down saves are in `_to_delete\sweep\saves\m<M>d<D>.sav`.
  - **Astrogation:** the 23 autowarp codes plus all 64 charted places from astro.db.
    - 86 trips engaged. Code 8 is refused with beeps because the ship is already there.
    - None froze. Long trips were still under way when the run ended.
  - **Engineering:** its five pages, DELEGATE, a power bar drag and TACTICAL.
  - **Holodeck:** films 0 to 6 and the scroll arrow.
  - **Library computer:** ten topics with an entry each, plus the astrogation and tactical buttons.
  - **Astrogation panel:** every button, plus its three exits.
  - **Pause menu:** save to a slot, then load it, from the bridge. The other rooms have no pause menu in the original (F30).
- **3. Conversation branches.** `tools/sweep/fork.py` forks at every choice: breadth first, depth 6, at most 40 runs per start.
  - It started from the 18 conversation starts found in part 1. Results are in `p2\s2\fork\`.
  - Complete trees: see the list under "Conversations run fully" below. The others hit the 40-run limit.
  - No new findings. Every branch of the w5 s10 Gatekeeper puzzle logs the known "Bad ACTIONID" (F22, original data).
  - The developer "magic wand" menu jumps to w2 screen 0x14. Its long scripted scene outlasts a step, as noted in part 1.
- **4. Walking in.** From part 1's logs there were 181 walk-in screen changes over 91 different from/to pairs.
  - 75 of the 141 entrances are reached by walking. None raised a flag apart from the known F21 (sound id 36).
  - The other 66 entrances are reached only by scripts, beam-down or the test jump.
  - F10, F12 and F16 happen after the test jump only:
    - The real walk-ins to w2 s10 draw the team normally.
    - w2 s14 has no way in during play.
    - Walking from s3 or s5 to s4 does not jump.
- **5. Open items.**
  - **F17:** original behaviour.
  - **F24:** original behaviour. The emulator gives the same lists and flags after loading b2.sav.
  - **F14:** still unverified (see "For the maintainer").
- **6. Failure paths.**
  - **Whole away team down:** fixed (F29). It now ends with the Admiral's log, as the original does.
  - **Ship lost by a story choice:** on the bridge, telling Data "Make it so" from slot 6 ends with the ship lost in the singularity.
  - **Ship lost in combat:** from slot 0, with DELEGATE on, Worf destroys the opening Garidian ship in about 19 s. That gives ending 9, the inquiry into the fugitives' ship.
  - **Slot 7, u2 and slot 9:** the plasma-discharge loss (ending 1).
  - **Winning ending:** w6 s16 with entrance 3 still plays the credits after the F29 change.

## Fixes (one commit each, regression set after each)

| Commit | Finding | What and why |
|--------|---------|--------------|
| e71bc71 | F29 | **Whole away team down.** When the last member falls, the away script changes to screen 0xfe with entrance 2.<br>The original's main loop (0x1319a) gets world +0x20 = 0xfe back from the away loop and calls 0x146b8 with that entrance at once. That shows the Admiral's log: the inquiry into the loss of Starfleet personnel.<br>Ours went back to the bridge and ran its triggers first, so the story carried on.<br>Checked in the emulator from slot 9's backup (w2 s10, the floor clicked until La Forge falls); ours now shows the same log. |
| f7fcb35 | F30 | **Esc opens the pause menu only on the bridge and away screens.** The original calls it from the bridge key handler (0x60fac) and the away screens (0x38fbd) only.<br>Engineering (0x6abeb), astrogation, the computer, the holodeck and the transporter room ignore Esc. All five were checked in the emulator from slot 6.<br>Ours opened the menu in every ship room. |
| 3216d23 | F28 | **Missing world.** A session whose world cannot be loaded now says so and logs FATAL. Before, it exited silently with code 1.<br>The original also stops with a fatal error here, so only the message is new. |
| 92f0525 | - | Beam-down and beam-up state goes through a temp file named for the process and is removed once read. Two copies of the game running at once wrote over each other's file, which sent parallel sweep runs to the wrong world. |

Tool commits (sweep driver, ship.py, fork.py, progress): 16d7b58, 00dfb57, 838fb11, 85fba12, ef573ff.

Regression after the last fix (tag q5):
- ctest: 6 of 6 passed.
- regress.py: 40 pictures identical to q0.
- scenes.py: identical to q0.

## Original bugs (behaviour of the 1995 game, left as it is)

- **F28.** The transporter with mission 1 or 9 in list mode beams to a world that does not exist, and the game stops with a fatal error.
  - Code: 0x6a559 sets 0x210a40 for any mission other than -1 or 0; 0x67e6e returns 0xb; ScreenLoadWorld then fails.
  - It can't be reached in play: every ship save has mission -1, and the scripts set 2 to 8. It was reached only with the test hook AFU_MISSION.
- **F22 (from part 1).** In the w5 s10 Gatekeeper conversation, every branch logs "Bad ACTIONID": a set-state on a reply that does not exist. This is the original data and the original's own log line.

## For the maintainer

1. **Walk detour (F14), still unverified.** The change is on the local branch `sweep-detour-unverified` (1381b85) and is not merged.
   - In the disruptor scene the hit member is taken away, and anyone walking in is hit too, so no walk past a lying body could be set up.
   - A save where the team has to walk past a downed member would settle it.
2. **Combat requests 0xc to 0xf (F2, from part 1).** Not changed, because of the rule against changing combat behaviour.
3. **Two endings reached but not compared in the emulator.** Both are scripted story endings that use the same ending path as the endings checked in part 1.
   - Data's "Make it so" from slot 6.
   - Slot 0's DELEGATE combat (ending 9).
4. **Pause menu in ship rooms (F30).** If you liked being able to save from engineering or astrogation, that was ours, not the original. It is now gone.
5. **Test-jump-only items (F10, F12, F16) and the magic wand jump to w2 s0x14.** They need a save that reaches them in play. They are low priority.

## Conversations run fully

Complete trees: w2s1 look 95,34,1; get 2,16,21; use 2,30,2; w3s3 talk 3,0,0; w3s4 use-on 3,13,0; w4s8 talk 4,1,1; w4s9 use 4,20,0; w5s6 talk 5,3,4; w6s9 use-on 6,24,3.

Every other start reached the 40-run limit (w2s1 talk 95,17,0 and its copies on w6s1 and w7s1, the magic wand 2,6,0, and the five w5 s10 Gatekeeper starts) before its tree was complete. Those trees are in `p2\s2\fork\<start>\tree.json`.

## Not tested, and why

- **Main story conversations at every mission start.** The fork used part 1's 18 starts. The mission-start saves m2..m8 now exist (`_to_delete\sweep\saves`), so a later run can fork from them.
- **Space combat:** checked for freezes only (rule).
- **Load from the title screen (new game, every difficulty):** covered by part 1's slot runs only.
