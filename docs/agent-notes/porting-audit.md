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

## 2026-12-12: 0x3b38c's flag (keys_blocked)
- Ported by its one obvious reader (0x38fbd tests it) instead of by what it does in the window manager.
  The bit is on 0x20fd28, an empty window 0x3bcf1 makes in front of the away screen's window 0x20fd34
  (0x1ae45 puts new children first). WindowDispatchEvent 0x1aab0: with +0x15 bit 8 set, events other
  than 8/9 do not go on to the windows behind. So the whole away screen (picture clicks, panel, moves,
  keys, and 0x3bc6a's tick: the triggers) is off, not only the right button and keys.
- Found by Frigis: Laraq's greeting sets it, Riker walks to him to talk (queued talk), the next
  conversation clears it. A click during the walk dropped the queued talk (0x37f93 flushes), so the
  screen stayed shut. Checked in the original (afu-dos-run, savegame made with AFU_SAVEAT, state memory
  patched to clear the bit): with the bit set the click is ignored, with it cleared Riker turns.
- Method: tools in /tmp/em on the VM; patch.py edits a dword in an AFS4 state (page list, 4096 bytes).
- Lesson: for a flag, look for every reader, including generic code that reads it through a pointer.

## 2026-12-12: the computer library table (0x15a1f8) was cut off at 30 of 71 entries
- Symptom: tricorder screen empty ("READING 1 of 0") on the Gatekeeper's planet. In the original an empty
  list is not possible: opening it would hit FatalError in 0x5760f (checked: "Internal Error" in the emulator).
- Cause: Laraq's greeting (w005c000, first response) carries misc result 8066; 0x5732a(idx 66) maps it through
  the table 0x15a1f8 to library entry 244 and learns reading 50000 (Mission Objective). Our table stopped at idx 29,
  so 8030..8070 (readings 8064..8070) and the bit results 9xxx/10xxx for idx 30..70 did nothing, silently.
- Fix: the whole table (71 u16, read from the original's memory; the readings table 0x15a288 follows it).
- Lesson: when copying a table out of the original, read up to the next known object, not the first entries
  that happen to be used; and an index that falls outside a table should log, not return "none".

## 2026-12-12: room start-up events (0xa139a): two mistakes, most rooms affected
- Symptom: the Chodak maze (world 5 screen 4) showed every floor tile, and all were walkable.
- The start record's event goes through ObjectDelay as {event, object, +0x18, +0x14, +0x1c, +0x20}; the
  queue calls ObjectExecute(object, event, who = +0xc, other = +8). So who = record +0x14, other = +0x18.
  Ours had them swapped; the maze's "screen start" (only for who = itself) never ran, so its tiles stayed on.
- The event table 0x1683d0 is dwords 0,1,2,1,4,5 then 0, indexed without a bound. Start records use 2, 3, 6;
  ours had 6 entries and skipped index 6: 25 of the 34 rooms with a start-up event never ran it.
- Lessons: read the original's memory for a table's real length (second time today, see the library table);
  for a struct passed between routines, follow the field offsets into the receiving routine.

## 2026-12-12: table audit (Part 1): every constant table checked against the original's memory
- Tools: tools/audit/table_extract.py (our 163 constant arrays -> json) and tools/audit/table_compare.py
  (finds each in afu-dos-run states, AFS4 format, linear = Ghidra address + 0x7ff0000; flags a table
  whose next data label in the decompile lies past our end, and value differences). States used: a
  start-up state (1.5 s) and a bridge state. Record tables were checked by hand with dumps.
- Fixed: phaser muzzle table 0x159924 has rows for object ids 0..14 (rows of 0x48), ours had 8 and
  wrapped ids 8..14 onto 0..6; mission 3's kit list (0x16119c +0x14) ends with 0x30428 (field unit C),
  ours stopped at 0x30427.
- Checked and fine: library table, start-up events (fixed earlier today), kEnds (16 by the loop),
  impulse rates (10), planet palettes (7 used of 8), looks, sizes, time codes (23 by the loop), pads,
  masks, bridge crew, transporter rows/kit slots/voices/targets, warp rates, engineering frames.
- Note: kCry (0x16846c) is 10 entries in the original; ids 10..13 read the next variable. No crew id
  is above 8, so ours keeps the start-up values for them.
- Not covered: values written as immediates in code (most small tables without an address), space
  combat address lists, and tables we replaced with code (Part 2: per routine as it is touched).

## Next
- Review callees.txt HIGH items per routine (start with team_tick 0x37263 -> 0x3cc8c/0x3cc74,
  apply_screen_entry 0xa139a/0x3b13f, setup_screen 0xa1c49, fab55e 0xab55e, start_mission 0x1319a/0x696db).
- Differential runs against the original (afu-dos-run, same savegame, scripted input, object-table diff):
  see the 2026-12-12 microgenerator check for the method (load row 9 via Esc / LOAD (205,265) / row y
  68+21*n / LOAD; ms:p peeks; walk lists from [0x82015b8]+0x90 / +0x7c / ...).

## Pass 2 (2026-12-12): front-end copies, deferred actions, computed lookups
- Front-end copies of game state: the current person (0x20fda4) was kept twice (our crew list + index,
  and world +8, synced from world +8, which scripts and 0x37263 also write). Now one value in the host,
  set only where the original sets 0x20fda4 (0x3bcf1 entering, 0xae294 loading, 0x36f51). Clicks set
  world +8/+0x10 to it first (0x37f93, 0x3928c). The phaser setting was kept twice too: one value now.
  Checked and left: the item in hand (cleared when it leaves the carried list, 0x39be9), the scroll offset,
  the panel mode, the action line.
- Deferred actions: timed results (0xa7be9) ran from a list made before any of them ran; the original
  walks list 0xa8 by position and runs each at once, so one timer's script changes what the next sees.
  Now one pass in order. Left as is: queue 1 (one pass already), triggers (the first that fires),
  advice (one line). Action squares (0x37263): now one pass over the team in list order; a walker uses
  every square of its region in turn, and squares the use's screen change put away are not used
  (before: one per walker, posted together, so a second walker's square ran on the new screen).
- Computed lookups: the file names our code builds match the original's own formats, except the
  screen pictures (fixed, a256265). Voice names come from the exe's tables (table audit). Sprite flag
  0x08 (0x329bc) draws nothing in ours: never set by our player; not seen in the data so far.
