# Pause menu (main/adminmnu.cpp) — done 2026-12-06 (commit 9590b27, local)

Opened by Esc (0x38fbd → 0x38b54) or the panel's computer button (0,0x1a5)-(0x2d,0x1df) on release (0x39e0a). Module src/game/away/pause_menu.cpp, wired in src/platform/game.cpp. The game clock stands still while it is open (0x1200d puts GameClock back); the menu has its own clock for the lights.

## Layout
- adminmnu.spr at (320,480), picture sets 0 main, 1 load, 2 save, 3 new, 4 quit, 5 sound (0x24492). Windows (0x115fe) are relative to (112,0).
- adminmnu.mrg pictures are copied opaque (0x32b99): TEXT 14/15 on, 12/13 off at (144,370); difficulty 6–11 (or 28 disabled while an away team exists) at (294,323); RESUME 16/17 at (374,431); SOUND LEVELS lit 22 at (144,322); CANCEL lit 25 at (0x112,0x10d); NO lit 26 at (0x165,0xa8); YES lit 27 at (0xbc,0xa8).
- Row highlights (0x329bc, centred): save 2 (row 9: 4), load 3 (row 9: 5) at (163, 50+21k).
- Text: header font3, centred in (0xd8,0x15)-(0x178,0x25), measured offset (−2,+6). Names font2 at (174, 62+21k); the chosen row in font3 one pixel higher; the save state appends "_  ".
- Lights (0x1139a, every 0x14 clock, 0x11e06): top 11 at (155+13i, 15), bottom 14 at (303+13i, 388), pictures 18/19/20 for counters 0/1/2; a bright head runs along with a dim tail.
- Sound bars: 23 dark / 24 lit at x 176 (effects) and 334 (music), y 237 down to 81 step 6, lit when y ≥ 0xf0 − vol×0xa2/0x7fff.

## Behaviour
- LOAD / SAVE / NEW / QUIT / SOUND act on the press (beep7.mac); a second SOUND press goes back. TEXT / DIFFICULTY / RESUME are two-picture buttons acting on release (softbop.mac). List clicks beep14.mac. rgcd.mac on opening.
- List clicks (0x1093f, screen coordinates): rows 58+21k..79+21k; CANCEL x 0x112..0x16c, y 0x10d..0x180; YES x 0xbc..0x11a, NO x 0x165..0x1c7, y 0xa8..0xb9. The lit picture shows 0.1 s (0x14804(1) = 29 clock units) before the action. A load row shows chosen for 0.1 s, then loads.
- Sound: effects column x 0xb0..0x12e, music 0x14f..0x1cc, y 0x52..0xf2; value (0xf4−y)×0x7fff/0xa2, below 800 → 0; follows the mouse while the button is held. Native applies effects to sounds and voices, music to the sound bed.
- Name typing (0x11e46): Enter saves, backspace deletes, Esc closes the menu (any state); at most 0x1e characters and text width ≤ 0x100; @ [ \ ] ^ ` and 0x7b and above are refused.
- Files: savegame.<slot+1> for both load (0x10081) and save (0x10265); NEW loads savegame.0; savegame.idx holds 9 × 0x1f names ("Save Game n" when missing). A failed load returns to the list (state 1) keeping the current picture set, as the original does. Quit YES closes the game.
- Without enhanced state, 0x3bcf1 chooses the starting team member with 0xab0f9. Native restarts its session from the file and keeps the window.
- Native only: a save made on the bridge showed a message (the bridge was not native yet at the time; since done: "The pause menu loads bridge saves").

## Enhanced saves (0.3 development)

The original slot names still occupy nine 31-byte records. The first nine rows map to slots 1 through 9, followed by existing OpenAFU slots in numeric order. Save adds one new row at the end. The list tracks the visible offset separately from the selected row. Scrolling a selection offscreen cancels editing so Enter cannot overwrite an unseen slot.

`save_slots.cpp` writes the original bytes and keeps optional details beside them in `savegame.N.afu` or `openafu-N.sav.afu`. The first line holds OpenAFU-1 and the SHA-256 of the whole save. The next line holds a quoted extra-slot name. The last line holds the crew ID (-1 for none), item count and display-order IDs. An optional trailing line, `wide <speech x> <choice x>`, holds signed positions relative to the original picture. A value of -4096 means that box uses its original position. Older files without the line still load. Only slot labels are read when listing files. The loader verifies the hash before applying crew and item data. New items follow existing items and removed items drop out. Inventory display order never rewrites the host's list 0x80.

For compatibility checks, copy an extra .sav to a spare numbered slot in an isolated emulator save folder. Load it in the original, overwrite it via the original menu, then reload in OpenAFU with the earlier companion still in place. The original choice of crew should return.

## Checks
- Harness screens (fx/mm*.png, mq.ppm.*): main, load list, save naming with a typed letter, sound levels — identical pixel for pixel except the pointer and the light phase.
- A save written from the menu compares with the original's save of the same moment like before (only the known uninitialised padding differs).
- Test hooks: AFU_CLICK x+3000 = a key (ASCII 27/8/13/letters); AFU_SAVEDIR = save folder; test times go on across a menu load.
