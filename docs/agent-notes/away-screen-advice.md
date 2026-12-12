# Away-team screen: crew advice, voices, sprite sounds (addendum to away-screen-native.md, 2026-12-05 night)

## Advice
- Talking to a crew member runs its talk text "!" or "!n" (n = level digit; none = 2; 3 = no advice). TalkSay 0xafd5f '!' branch: the adviser is the object talked to (its id, at most 15); advice number DAT_0020fdcc (−1 none).
- 0x3cfa9 reads the world's advice file `w%03da000.dat`: blocks "#", "<number> //comment", "<time>", level-1 lines "Name,text", "~", level-2 lines, next "#". Level 2 skips one "~". Names case-insensitive, table 0x159838: ANYONE 15, PICARD 0, RIKER 1, DATA 2, TROI 3, WORF 4, CRUSHER 5, LAFORGE 6, CARLSTROM 7, BUTLER 8; text after the comma (spaces skipped) to the line end. "@…" → conversation in the current sector; plain text → said with voice 0xb04fb('h', adviser, sector, level, number). No advice and the adviser is in the away team → "@95,34,42".
- Advice number: 0x3ccc4(a, b) — a −1 leaves it, a ≥ 0 sets it, other negatives clear it; b = advice timer. Set at the end of a screen change from screen entry +0x24/+0x26, overridden by a saved screen-info diff (type 0x10, key = screen id, sector at +0x10, +0x30 advice, +0x32 timer; 0xad6d4); and by screen results.
- Screen change 0xa139a sets world +0 to 0; the outermost Execute calls 0xa139a while world +0 is set.
- Checked: Gatekeeper save, talk to Data → conversation 19 situation 10 by Data, as the original; Gatekeeper behind the door → conversation 13 situation 28, nothing said, in both.

## Voices (VoiceFileName 0xb04fb, cdecl: kind, who, a, b, c)
- None when b or c is −1. who > 9 → 0xff. a == 0xfe or kind 0 → "%02x%02x%02x%02x.vac" (a, who, b, c); else "%02x%c%1x%02x%02x.vac" (a, kind char, who, b, c).
- Callers: conversations kind 0 with the response's (f0c, f10, f08) (step.cpp); descriptions (text "|…") kind 'l' with description +0xac, i16 +0xb0, +0xa8; plain talk text kind 't' with object +0x38, i16 +0x3c, +0x34; advice 'h'.
- Checked: looking at the stasis field opens fe01038c.vac in the original and natively. Native front end keeps the box until the voice has played (click skips).

## Sprite sounds
- Sprite blocks (tags stored reversed in the files: "FDNS", "IGID"): SNDF plays a named .mac file (0x22708; 30 in the game, e.g. weld.mac, assimil8.mac); DIGI sound data in the sprite (207) — 0x239d8: +4 kind (≠2 sets a flag), +8 volume %, +0xc loop/mode, +0x10 rate (22050), ADPCM from +0x14, length − 0x1c.
- Native: `away::SoundPlayer` on `Room::sounds`; openafu-away mixes on SDL streams. Not yet heard by the maintainer at the time; DIGI looping not done.

Native commits (local): 6a229f1 advice, 61b7799 voices, ead5f62 sprite sounds.
