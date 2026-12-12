# Chodak transporter (world 2): how it works and what was checked

## Places
- Screen 8: first Chodak pad (where the Chodak master meets the team). Screen 13: pad near the Hall of Records.
- Screen 17: the console close-up, reached from either pad (panel 0x2080b/0x2080e on 8, 0x20d02 on 13).
  Entering from 8 makes button 0x21110 active (router 0x21111, printer 0x21112, timer 0x20816 "energize-8");
  from 13, button 0x21100 (router 0x21114, printer 0x21115, timer 0x20d09 "energize-D").
- Screen 1 is the "pattern buffer": crew beamed out but not yet landed are kept there (holding screen).

## Address grid
- Left column of three lights (0x21103-05) = row 1..3 (state of 0x21103); top row (0x21106-08) = column 1..3
  (state of 0x21106). Cell G = (row-1)*3 + column, as the console's own messages name them.
- Start states: 0x21103 = 2, 0x21106 = 3 -> G6, the address of the first pad (screen 8). The console shows
  where it is the first time it is used.
- G6 = first pad (screen 8), G7 = Hall of Records pad (screen 13).
- G2, G5, G8 (middle column): "Terminal G2/G5/G8 offline". G1: "Assertion error", then "No message provided".
- G3, G4, G9: "Router failure": the crew on the pad are beamed into the buffer (screen 1); the printer then
  alternates "Subject in temporal loop" / "Integrity loss imminent" until they are brought out. Nobody dies.
- Big button: energizes everyone on the pad except the one at the console. Bar gauge: a self-timer (timer
  object) so the last person can leave the console and stand on the pad (action square "AS-panel char beam").
- Rescue: with the crew in the buffer, dialling a pad's address and pressing the button lands them there.

## Printer (0x21112 / 0x21115) state machine (t_021100.bst records 0-9)
st1 "Router failure" (+ Picard: panel malfunction) -> st2 "Subject in temporal loop" -> st8 "Integrity loss
imminent" -> st2 ... (loops). st3 "Assertion error" -> st4 "No message provided" -> st0 "Select destination".
st5/6/7 G2/G5/G8 offline -> st0. st9 "System reset" -> st0.

## Checked against the original (same save, same clicks, 2026-12-12)
- From the screen-8 side and the screen-13 side: all nine settings with the big button (same messages and
  outcomes); failure then rescue (crew land, La Forge "What happened?"); self-timer with the walk onto the pad.
- Timing: the emulated original loads files and screens several seconds slower (disk emulation); compare
  events relative to each other, not by the clock. Emulator events must be given in time order (ev.py).
- Found and fixed while checking: 0x36f51 current person after a beam (1ec6e98), the action line after a
  screen change (1ec6e98), walk arrival for members moved out of the team (443a9b4), hidden pictures for crew
  kept on another screen (b3113de), screen pictures named by sl%03d.scr (a256265).
