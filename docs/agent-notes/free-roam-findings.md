# Free roaming and unused content (checked 2026-11-29)

Method: parsed every object, phaser and conversation file with afu-formats (records.cpp from openafu-src12), plus a raw scan for "@w,c,s" talk tokens, cross-checked against the decompile. Scripts: device VM ~/work/scan (dump.cpp, an.py, names.py; temporary).

## Random encounters exist (sector-based)
- bridge.cpp 0x625c7: each time the ship enters a new sector (position/20, 8x8x8 grid), it looks up the sector type (table 0x16068c via 0x5e59c: 0 Federation, 1 Romulan, 2 Neutral Zone, 3 Z'Tarnis Nebula, 4 nonaligned) and calls 0x5036d(type, previous type).
- 0x5036d first disarms pending encounter triggers that belong to the region being left (table 0x15a12a, triggers 0xd0..0xdf), then arms one random trigger:
  - Federation (only after flag object 0x5f0605 "Did Rom. Invasion"): triggers dc/dd -> Chodak probe scenes 56/57.
  - Romulan space: 100% on entry, 25% per further sector. Before invasion: d3, d8, d9, da -> scenes 37 (Romulan), 55 (Chodak+probe), 53, 54 (probes). After: cf (scene 81, three Romulans) or d1 (scene 35).
  - Neutral Zone (after invasion): 1 in 5 d2 -> scene 36 (Romulan); otherwise trigger 3 (bootup trigger, nothing new).
  - Nebula (after 0x5f0606 "Did Chdk Invasion"): cf, d4 x3, d7, db -> scenes 81, 38, 48 (Ferengi), 55.
  - Nonaligned: nothing.
  (Note: astrogation.md, "Random encounters", has the later, corrected reading of the story flags.)
- Trigger N (trigger.dat) = object 0x5f03NN with a delay (3-120 s); the object's Communicate result (kind 10) sets the space scene (world 0x10 screen) in 0x167f8c and starts combat.
- Communicate result kinds: 0-8 open a world-0x5f conversation ("@95,conv,sit"); 10 and 16 start space scene N; 11/17 set scene without starting; 9 and 12-15 other.

## Engine stubs (planned, never built)
- Result kind 10 "Planet" (0xa5047) does nothing; kind 12 "Encounter" (0xa50a6) only prints "Encounter react type not implemented". No data file uses either.

## Unused space scenes (world 0x10, 40 total)
- Never started: 1-8 (developer test line-ups), 32, 33 (Romulan), 82 ("Mother" + Klingon).
- Only reachable from conversation 5f/35 "*Test* Space Combat" (developer test menu): 40, 49, 50, 66, 68, 69 (Klingon Bird of Prey).
- Screen list w_10scrn.bst names: "Example Chodak/Klingon/Romulan/Probe/Enterprise/Meleiu" (Meleiu: a species that never appears in the game), "Klingon", "Klingon 'Mother'", "3 Warbirds", "Admin Warbird", "Starbase", "Rom Ayers".

## Tactical combat: ship AI scripting (space/tactics.cpp)
- Every ship type runs a "tactic" script (Game\*.bin: enterprs, nowarp, romulan, romulan2, garidian, chodak, klingon, klingon2, ferengi, probe, shuttle, pentara, tybak, brodnack, warbird, bx). Pages (MAIN, KERNEL, CORE, OFFENSE, DEFENSE, WAY_PT...), DO commands (bearing, speed, position, waypoint, orientation, system, message, acquire, fire, story, switch, button, menu, engage lock/unlock, branch, subroutine) and WHEN conditions (fired upon, story, system, position, waypoint, orientation, speed, proximity, time delta).
- enterprs.bin: named maneuvers for the Enterprise AI/"delegate" mode: Close, Shadow, Sulu, Reacquire, Reverse, Protorp, April, Cochrane, Evade, Protect, Retreat, loops (hard break 360, medium/large loop, Immelmann twist), barrel rolls, jukes, waypoint boxes. Enemy files share the loop/attack set (Star attack, Speed star, Stalk and release, Hide and seek).
- The script language supports player-facing Button/Menu commands and story hooks; not checked which are used.
- Klingon Bird of Prey: complete tactic files (klingon.bin, klingon2.bin) and damage tables (klingon.dmg) — only reachable via the developer test scenes above.

## Developer easter egg (space/help.cpp 0x98384)
- Under a set of flags (0x20fb70 set, selector 0x10332c in 0..7, 0x18955c == 1) the space view spawns objects with model 10 and tactic BX.BIN ("Welcome to the next level.", SEEK/WAIT) at random positions, with messages "Hey, Mike Rhing. How's Florida?", "Every picture tells a lie.", "Polygonal problems attributed to Steve Speer." Trigger (probably a cheat key) not yet found. Same function handles key reassignment ("F1/ESC cannot be reassigned").

## Engineering (engineer/*.cpp)
- Detailed damage model: per shield facing (dorsal/ventral fore/aft...), units per deck, warp and fusion reactors, photon penetration of decks and the core, concussion damage, self-destruct. No clear signs of cut engineering features; AI debug lines ("%s is gonna be nuked", "%s is lame", "Get me outa here") are developer logging.

## Unused conversations (182 files; developer index in w_XXXcon.bst gives names)
- Never started by anything: world 10 space hails 0 "Hail Chodak 001", 1 "Hail Starfleet", 2 "Ferengi Hail" (Ferengi trader dialogue); 5/7 "Laraq, Visit 2" (57 KB, early draft of 5/2, 25 unique lines); 6/11 "brodnack lied"; 6/22 "where are you..."; 4/22 "Who did it"; 4/9, 4/10, 4/12 comment stubs; 7/13, 7/23, 7/26 small.
- Easy/Hard Advice conversations also show no script start; probably started by the hint system in code (talk.cpp "Fire Advice"), not confirmed.
- A few "@" matches in w03xxobj/w5f06obj files point at non-existent conversations; likely binary false matches.
