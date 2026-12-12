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

## Next
- Review callees.txt HIGH items per routine (start with team_tick 0x37263 -> 0x3cc8c/0x3cc74,
  apply_screen_entry 0xa139a/0x3b13f, setup_screen 0xa1c49, fab55e 0xab55e, start_mission 0x1319a/0x696db).
- Differential runs against the original (afu-dos-run, same savegame, scripted input, object-table diff):
  see the 2026-12-12 microgenerator check for the method (load row 9 via Esc / LOAD (205,265) / row y
  68+21*n / LOAD; ms:p peeks; walk lists from [0x82015b8]+0x90 / +0x7c / ...).
