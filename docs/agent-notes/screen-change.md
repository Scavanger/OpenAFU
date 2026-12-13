# Screen change: original 0xa139a vs the port (audited 2026-12-12)

Port: `ScriptHost::change_screen` (src/game/away/script_host.cpp), with `put_away_screen` (0xa2360), `place_downed_crew` (the 0x78 part of 0xa1953), `place_list` (0xa1c49), `screen_entry` (record + 0xad6d4), `apply_screen_entry` (world +0x3c..+0x5f) and `screen_startup_event`. Loads and mission starts go through `enter_screen(from_save)`.

## The original, step by step
1. 0xa2360 on the old screen (always, also when leaving for the ship): its file's objects and those moved to it are unloaded; crew moved there (lying, 0xa5415) only lose their picture; list 0x88 (action squares) freed.
2. EventQueueService(0, 3); list world +0xe8 freed.
3. World 0 or 0x5f: list 0x8c unloaded, world buffers freed, +0x24 = 0x5f, cached world/screen = -1. Done.
4. Otherwise: ScreenLoadWorld when the world differs from the cached one or flag != 0 (world +0x20 = -1 meanwhile); world +0 = 0; 0x22ce4(0) stops the sound bed (music or ambient: one channel); 0x237a0(0x7fff); 0x1bdea frees window backings.
5. New entry (local_20) and old entry (local_24, the cached screen). world +0x20 = screen; cached = screen.
6. Entrance: world +0x28, made 0 when the new screen is a close-up (entry +0x28) or, if -1, when the old screen was a close-up or flag != 0. Not -1: 0x3fbb7 (region data and its state record) is loaded; -1: the previous screen's regions stay (same room, other view).
7. 0xa1953: the screen's objects (file, then moved here); crew in 0x78 kept on this screen: their sprite is put back in place. 0xa2360 (or the beam that sent them) ran 0x24090 on it, which clears its animation (+0x8c = -1), but the emulator shows the picture is still drawn: a member left stunned is seen lying there again when the team comes back (checked 2026-12-13, Picard downed by the disruptor on world 2 screen 10, team out to screen 9 and back). Those who came round get up (0xa52f8: animation 0x39, since +0x8c is -1) and join the team, so 0xa1c49 below places them standing. Crew kept elsewhere: hidden. List 0x8c objects get this screen.
8. at_entrance = (no old entry or old not a close-up or entrance != -1) and new not a close-up.
9. 0xa1c49(0x8c, closeup, at_entrance, 0); 0xa1c49(0xa4, closeup, 0, 0); if flag == 0: 0xa1c49(0x7c, closeup, at_entrance, index of world +0x10 in 0x7c + count of 0x8c).
10. 0xad6d4: a kept screen-info diff (type 0x10) applied to the entry; world +0x3c..+0x5f = entry +8..+0x2c.
11. Start-up event (ObjectDelay(event, 1)) when the entry names one, flag == 0 and the old screen was not a close-up.
12. 0x3ccc4(entry +0x24, +0x26) when +0x24 != -1 (the advice and its timer).

0xa1c49 per object: close-up or not active (+4 & 0x20): screen byte set (not for 0xa4), picture hidden. An object that already has a sprite is placed again when its screen byte is this screen (then without the entrance, except list 0x8c) or it is a crew member in list 0x7c; any other existing sprite is hidden. Otherwise placed: at the entrance's slot (sl%03d.scr, world +0x28 & 0xf, place (4 - index + n) % 4) when at_entrance; picture made from +0xe; size from the region (not in inventory); pose 0x4e when well, else the pose it had if 0xc..0x46; entrance +0x80: each walks a few steps in (ObjectExecute walk, offsets ((size * 0x1e + 0x80) >> 8) * {-1,0,1}[(rand >> 4) % 3], table 0x1683c8). List 0xa4 objects only show on their own screen.

Callers: 0xa92ee (screen result, flag 0), 0x1319a (mission start, flag 0, entrance from world +0x38), 0xae294 (load, flag 1, then 0xa1c49 on 0x7c/0x8c/0xa4 without entrance and pictures for 0x78), 0xa0c14 ScreenLoadWorld(0), 0x306ab (debug "Which screen?").

## Fixed in this audit
- Old screen put away first also when leaving for the ship.
- Lists 0x8c and 0xa4 placed (they were not: people travelling with the team had no picture after a change); inactive team members get no picture; flag != 0 places no team.
- Entrance rule and the close-up return (no entrance places, no start-up event when coming back from a close-up).
- Entrance +0x80 walk-in.
- The screen record copied whole into world +0x3c..+0x5f with its kept change; the start-up event uses the changed record; the advice timer only when the record names advice.
- The sound bed stops at a screen change (the port kept mission music playing across rooms).
- Loaded saves place 0x8c/0xa4 and the crew lying on the screen.

## Mission start (fixed 2026-12-12)
0x1319a after the transporter: ScreenLoadWorld(world +0x34, 8 -> 5), world +0x28 = +0x38, 0xa139a(+0x30, 0), 0x3b13f, then 0xa1c49 per team member with its transporter pad (list node +4) as index, then 0x3bcf1(world != 6) (beam-in effect, the away loop). The per-member 0xa1c49 moves nobody: each member already has a picture on this screen, and 0xa1c49 only places again objects of list 0x8c in that case (boundary reset otherwise). So the team stands at the entrance's places in team order from the current member, not by pad.
Port: the beam-down saves the state with the world, screen and entrance set (no positions); the new session builds the room with no team and calls ScriptHost::start_mission(), which runs the same arrive_on_screen as a screen change (coming from no screen): entrance placement and walk-in, the record, the start-up event (queued; it runs after the beam-in effect, which keeps the runner busy), the advice, the sound stop. The beam-in no longer runs the start-up event itself.

## World changes mid-mission (checked 2026-12-12)
- Only the screen result (0xa40ec) can set a new world (+0x24); the beam result refuses other worlds in the original too ("Interworld beaming now supported yet", fatal), and the port mirrors it.
- On a world change the original reloads the world (screen list, entrance table, advice) in 0xa139a; the port reads those by world number on every change (screen list, sl%03d.scr, w%03da000.dat, the room and its sprite list), so they follow. TRIGGER.DAT is global. Region state records are kept per (world, screen) in both.
- The old screen is put away with the old world's list (0xa2360 runs before the reload in both).
- The "previous screen" for the close-up rules is looked up in the new world's list by the old number, as the original does after replacing the list.
- Tested: Cymkoe main engineering (world 4) straight to world 5 screen 4 (AFU_GOTO="5,4").

## Still different (known)
- Step 6's "regions stay" case (entrance -1 between two non-close-up screens): the port always loads the new screen's regions.
- With at_entrance and no matching slot the original writes stale locals into the position; the port keeps the position.

## Mission 6 (checked 2026-12-13 in the emulator)
0x696db with world +0x34 == 6 (the Unity Device, by shuttlecraft) shows no room: 0x6a163, 0x3b13f, 0x6a559(0) (the mission's crew and kit from table 0x16119c into the team at once, whatever the difficulty), no sliders 0x6955c, no dissolve 0x694db, then 0xb. 0x1319a calls 0x3bcf1(world != 6), so world 6 gets no phaser reset (world +0x18 kept), no beam-in and no mission music. In the original the bridge stays up until the away screen has loaded (black while loading).

## Object set-up before the team (fixed 2026-12-13)
0xa1953 loads the screen's objects (0xa7a3b -> 0xa7eac set-up) before 0xa1c49 places the team, so an action square's set-up use (a member in its region) sees the regions the members had so far, not their entrance places. The port set objects up after placing the team, which fired squares under the entrance places on arrival. On a load, 0xae294 runs 0xa139a(screen, 1) before the team lists are read, so no square fires; the port set objects up with the team loaded, which ran scripts synchronously during start-up and froze when one waited (a phaser shot): seen with AFU_GOTO=2,10 (team arriving on the disruptor squares). Port: ScriptHost::load_screen_objects(with_team), called first in arrive_on_screen and in enter_screen (without the team for a save).
