# Screen change: original 0xa139a vs the port (audited 2026-12-12)

Port: `ScriptHost::change_screen` (src/game/away/script_host.cpp), with `put_away_screen` (0xa2360), `place_downed_crew` (the 0x78 part of 0xa1953), `place_list` (0xa1c49), `screen_entry` (record + 0xad6d4), `apply_screen_entry` (world +0x3c..+0x5f) and `screen_startup_event`. Loads and mission starts go through `enter_screen(from_save)`.

## The original, step by step
1. 0xa2360 on the old screen (always, also when leaving for the ship): its file's objects and those moved to it are unloaded; crew moved there (lying, 0xa5415) only lose their picture; list 0x88 (action squares) freed.
2. EventQueueService(0, 3); list world +0xe8 freed.
3. World 0 or 0x5f: list 0x8c unloaded, world buffers freed, +0x24 = 0x5f, cached world/screen = -1. Done.
4. Otherwise: ScreenLoadWorld when the world differs from the cached one or flag != 0 (world +0x20 = -1 meanwhile); world +0 = 0; 0x22ce4(0) stops the sound bed (music or ambient: one channel); 0x237a0(0x7fff); 0x1bdea frees window backings.
5. New entry (local_20) and old entry (local_24, the cached screen). world +0x20 = screen; cached = screen.
6. Entrance: world +0x28, made 0 when the new screen is a close-up (entry +0x28) or, if -1, when the old screen was a close-up or flag != 0. Not -1: 0x3fbb7 (region data and its state record) is loaded; -1: the previous screen's regions stay (same room, other view).
7. 0xa1953: the screen's objects (file, then moved here); crew in 0x78 kept on this screen shown where they lay, getting up (0xa52f8) if they came round, others hidden; list 0x8c objects get this screen.
8. at_entrance = (no old entry or old not a close-up or entrance != -1) and new not a close-up.
9. 0xa1c49(0x8c, closeup, at_entrance, 0); 0xa1c49(0xa4, closeup, 0, 0); if flag == 0: 0xa1c49(0x7c, closeup, at_entrance, index of world +0x10 in 0x7c + count of 0x8c).
10. 0xad6d4: a kept screen-info diff (type 0x10) applied to the entry; world +0x3c..+0x5f = entry +8..+0x2c.
11. Start-up event (ObjectDelay(event, 1)) when the entry names one, flag == 0 and the old screen was not a close-up.
12. 0x3ccc4(entry +0x24, +0x26) when +0x24 != -1 (the advice and its timer).

0xa1c49 per object: close-up or not active (+4 & 0x20): screen byte set (not for 0xa4), picture hidden. Otherwise placed: at the entrance's slot (sl%03d.scr, world +0x28 & 0xf, place (4 - index + n) % 4) when at_entrance; picture made from +0xe; size from the region (not in inventory); pose 0x4e when well, else the pose it had if 0xc..0x46; entrance +0x80: each walks a few steps in (ObjectExecute walk, offsets ((size * 0x1e + 0x80) >> 8) * {-1,0,1}[(rand >> 4) % 3], table 0x1683c8). List 0xa4 objects only show on their own screen.

Callers: 0xa92ee (screen result, flag 0), 0x1319a (mission start, flag 0, entrance from world +0x38), 0xae294 (load, flag 1, then 0xa1c49 on 0x7c/0x8c/0xa4 without entrance and pictures for 0x78), 0xa0c14 ScreenLoadWorld(0), 0x306ab (debug "Which screen?").

## Fixed in this audit
- Old screen put away first also when leaving for the ship.
- Lists 0x8c and 0xa4 placed (they were not: people travelling with the team had no picture after a change); inactive team members get no picture; flag != 0 places no team.
- Entrance rule and the close-up return (no entrance places, no start-up event when coming back from a close-up).
- Entrance +0x80 walk-in.
- The screen record copied whole into world +0x3c..+0x5f with its kept change; the start-up event uses the changed record; the advice timer only when the record names advice.
- The sound bed stops at a screen change (the port kept mission music playing across rooms).
- Loaded saves place 0x8c/0xa4 and the crew lying on the screen.

## Still different (known)
- ScreenLoadWorld is not modelled as a cache: the port reloads the room every change. A screen change into another world mid-mission takes `world +0x24` but does not reload world-level data the original reloads (screen list, entrance table, advice file are read per call in the port, so they follow; triggers and anything else loaded once per world should be checked).
- Step 6's "regions stay" case (entrance -1 between two non-close-up screens): the port always loads the new screen's regions.
- With at_entrance and no matching slot the original writes stale locals into the position; the port keeps the position.
- Mission start (beam-down) does not go through change_screen: the session start places the team itself and posts the start-up event after the beam-in effect.
