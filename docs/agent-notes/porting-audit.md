# Porting audit (2026-12-12)

Why: the bugs the maintainer hit on 2026-12-12 (astro speed, held item, downed crew, field units, microgenerator x2,
doubled neuroscans hum) came from the same few porting habits:

1. A routine's helper side effects dropped (0x4828f -> 0x49e6a, 0x24492 -> 0x24f2f, 0x39be9 hand,
   0x240f2 sprite sound).
2. Silent stubs: an interface function that does nothing (the sprite host's sub() -> no FRAM/OBJS/SETI).
3. Narrowing: original handles every object, port only the crew (walk_start).
4. Hand-written stand-ins for an original routine (mission start, screen change, fake arrival marker).
5. Misread decompile (pick-size rule inverted, 4x wait units) - check the assembly when in doubt.
6. Lifetimes: created but never destroyed, or lost on replacement (sounds, room hooks).

## Tools (tools/audit)
- `stubs.py ROOT` - every `override` that is empty / returns a constant / only logs / throws NotHandled.
  Output: docs/agent-notes/audit/stubs.txt (15 on 2026-12-12).
- `callees.py ROOT tools/audit/decomp_calls.tsv` - for each of our functions, the original routine(s) it
  ports (cited in its name, header comment or first lines), and every routine those call that our port
  never reaches (by address, by a verified name, or through one of our functions that ports it).
  Callees that only read (no memory writes, transitively) are left out; ranked HIGH (newobj/, objects/,
  lib/sprite, movement/, engineer/), MED (sound, astro, bridge, space), LOW (graphics, runtime).
  Output: docs/agent-notes/audit/callees.txt. 2026-12-12: 336 pairs, 211 HIGH (99 "not here", 112 never
  ported anywhere), concentrated in ~50 of our routines.
- decomp_calls.tsv columns: address, name, calls, module, size, memory writes (regex over the readable
  decompile, Study/decomp/sttng-readable).

Known noise: a function whose header cites the routines it *calls* is taken as porting them; lambdas are
attributed to the function around them; our helpers without an address in their header need an entry in
the alias table in callees.py (move_to, start_animation, ...). Better: put the address in each helper's
header comment.

## Stub review (2026-12-12)
- harmless: f56a3 (original only logs "Walk Object not supported"), f345ba / f148f8 / f14964 (redraw),
  redraw/fatal/sound_volume in the room's sprite host, f6ed42 (done inside f70173's repair_all),
  f1be4d_after_choice (a redraw pass).
- to check: fabe6a / faced6 (newobj/diff.cpp: the object's changes and phaser state recorded for the
  savegame / screen return; we keep objects in memory - check phaser data survives save and load);
  sprite host path() (0x25029 keeps the walk path's position at the picture corner each step; ours keeps
  Path.x/y apart - differs only if a sprite script moves a walker); sprite_set_bounds (0x1ae45 box used
  by 0x37607 hit tests; ours computes boxes itself); set_global_2114dc.

## Step 1 review done (2026-12-12)
Reviewed: the four stub items above, and the callee leads of screen entry (0xa139a / 0x3b13f), the stun /
kill squares (0x37263), damage (0xab389) and the fall (0xab260).
- Fixed: 0xabe6a / 0xaced6 were stubs. The phaser state (type-4 diff) of the crew was never recorded, so a
  stunned crew member came back well after a save and load; and an object only shot (no other change)
  lost its phaser state in a save. faced6 now records it at once where the original does (0xab389 end,
  the medical / phaser uses in 0xa92ee), fabe6a = flush_object (0xabe6a). Checked: the stun zone, then a
  save, now holds Riker's record (health 1, stun level 2); before, none.
- Fixed: 0xab260 plays the falling crew member's cry fe<id><n>.vac (table 0x16846c; Data none) through
  0x43197 (one kept sound, unloaded before the next). Was silent.
- False alarms: 0x37263 -> 0x3cc8c / 0x3cc74 are the flag bits 4 / 0xdb we set inline; 0xab389 RunEntries
  is our run_entries; 0x3b13f -> 0x3c7ff / 0x3c99a / 0x3cad9 / 0x2f03c are debug overlays and the debug
  menu, 0x3924c / 0x27bff redraw marks; 0xab260's snap to the path point changes nothing here (our object
  position already is the path point).
- Left, low risk: the sprite host's path() (only differs if a sprite program moves a walker),
  sprite_set_bounds (our hit boxes are computed, 0x37607 reads the sprite's box), set_global_2114dc.

## Next
- Review callees.txt HIGH items per routine (start with team_tick 0x37263 -> 0x3cc8c/0x3cc74,
  apply_screen_entry 0xa139a/0x3b13f, setup_screen 0xa1c49, fab55e 0xab55e, start_mission 0x1319a/0x696db).
- Differential runs against the original (afu-dos-run, same savegame, scripted input, object-table diff):
  see the 2026-12-12 microgenerator check for the method (load row 9 via Esc / LOAD (205,265) / row y
  68+21*n / LOAD; ms:p peeks; walk lists from [0x82015b8]+0x90 / +0x7c / ...).
