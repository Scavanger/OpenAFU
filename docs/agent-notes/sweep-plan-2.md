# Sweep, part 2: what the first run did not cover

Written 2026-12-13 after the first sweep (`sweep-report.md`). Same rules, tools and method as `sweep-plan.md` (read it, and `sweep-progress.md` for how to run the tools). Keep using `sweep-progress.md` (add a "Part 2" section) and finish with `sweep-report-2.md`.

## Before starting
- The Unity Device beam scene now has saves: `OpenAFU\_to_delete\sweep\saves\b2.sav` (world 6 screen 2, three of the team already beamed; click the transporter at (424,294) at 2000 and 5000 ms: Data walks on, is beamed, the screen changes to 3 at about 19 s and Picard beams in standing; he must never be seen lying down), `u2.sav` (on the ship at the Unity Device after Pentara's hail, before the Chodak Dreadnought scene), `fix.sav` (on the ship on the way to the Unity Device, arrives after about 19 s). Add the b2 scene to `scenes.py` and to the regression set. On 2026-12-13 the b2 scene was run with HEAD 21d45b2 and passed.
- First list which worlds exist in the data (screen lists, sl%03d.scr, w_XXscrn.bst) and which missions use them (mission 8 uses world 5, see bridge-port.md). The first run covered worlds 2 to 7 only. Find saves or mission starts that reach worlds 1, 8 and 9 if they exist (make a mission-start save through the transporter with AFU_MISSION, or with the ship-side driver below).

## Coverage to add
1. **Worlds not swept yet** (1, 8, 9 or whatever exists beyond 2-7): the same per-screen sweep as part 1.
2. **Ship side.** Extend the sweep driver (or add a bridge driver) so steps can act on the ship rooms. Cover: every bridge hotspot and crew talk; comms with each hailable object; each sensor record row; astrogation to every charted place and every script autowarp code (table 0x159f38, 23 entries); the transporter for each mission (1-9) at each difficulty (0, 1, 2), including mission 6 by shuttle (no room, crew Picard/Data/Worf/Butler, phaser setting kept); engineering pages and DELEGATE; holodeck films; the computer library; the viewscreen; the pause menu (save, load) from each room. Compare doubtful results with the original through `emu.py`.
3. **Conversation branches.** Fork at every choice: run the conversation once per option from a save made just before it, recursively, with a depth and run-count limit; list conversations whose every branch was run. Cover the main story conversations of every mission first.
4. **Walking in.** For every screen exit, walk the team through it (not the test jump) and record the arrival: entrance used, positions, start-up event, music, advice. The first run found most of its open items only after test jumps (F10, F12, F16); check whether any happens on a real walk-in.
5. **Settle open items from part 1 where a real save now reaches them:** F10, F12, F16, F17, F24. For F14 (walk detour), try to build the situation: down a crew member on an open floor (a disruptor or a phaser on stun), then order another member to walk across; compare both engines. Merge `sweep-detour-unverified` only if the emulator confirms.
6. **Failure paths:** all of the away team down; the ship destroyed (only if reachable without playing combat); every ending reached from saves left idle or from story choices.

## Still out of scope
Space combat behaviour (freezes only). Original bugs: record, do not change.
