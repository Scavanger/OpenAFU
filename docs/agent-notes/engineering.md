# Engineering — native (2026-12-06)

Status: the room and the ship's power/repair simulation are native (commit a84669e, local only). Code: src/game/engineering/systems.cpp (units, save block 7), sim.cpp (simulation, presets, voices), screen.cpp (the room); wired in src/platform/away_preview.cpp (open_engineering / close_engineering / engine_voices).

Original code: engineer/mech.cpp 0x6a934–0x6ef22 (room), damage.cpp 0x6ef23–0x70512, gl.cpp 0x70513–0x7515b (ship systems, panels, simulation), audio.cpp 0x7515c–0x75adb (voices), ai.cpp 0x75adc– (allocation, combat AI).

## How it was checked
- Harness dumps (Study/build/fx/engsim/d1, d2): ship record, units, bars and 0x1896a0 at 112.7 s and 119.9 s after opening engineering from astrofree.state. Running sim.cpp from d1 to d2's clock gives the same values within a few units (the rest is pass timing; the original's pass rate depends on the machine).
- Screens compared with the harness: all five pages, hover info box (Port warp engine), dragging a power bar with DELEGATE off (hv.*, dg.121000, pg.* in engsim). Matching except palette-cycling phase and timing.
- Heap pointers in the harness are DS-relative (use `p:` events, or `d:` with address − 0x7ff0000); statics use `r:`. GameClock = 0x159554; ship = [0x1896a8]; engineering struct = [0x1896a0].

## Room 9 (0x6abeb → 0x6aa52 → 0x6ad1a)
- Open: eng00a.pic (768-byte palette + 640×480), 0x70220 (bars from units, then 0x71968 clears unit +0x58/+0x5c and ship +0x54 +0x64 +0x68 +0x80 +0x84 +0x98). Delegate from difficulty when it changed since 0x161360 (initially −1): easy/normal on, hard off. Delegate on → 0x7a2cc(0x210d5c): levelN.dat (35 ints) into each unit's +0x98 and +0x90; level 4 the first time also raises the shields (0x7a560). Easy + in combat (0x210dc0) → offline (0x210ae4).
- Loop pass: every 0x12 clock palette cycles 0x71b26(0x77,0x7f) (0x72,0x68) (0x48,0x52), 0x71c37 diagram part (unit +0x2c, palette 1..12) green (entry 0x23) or red (0x10) when damaged, 0x71d68 hovered part blinks grey 0x20 every 0x24. Then 0x7205a Total Power, 0x727c6 simulation, 0x733b0 changed bars, WEAPONS page torpedo count (ship +0xa0, font 2 at 0x15e,0x150).
- Hit test order: buttons BRIDGE (490,390,610,423) TACTICAL (490,424,610,459), DELEGATE (360,391,442,454), tabs (139,y,239,y+28), labels, bars (x−7,y−3,x+0x7a,y+0x15), frames, pictures; strict inequalities. Hover on a bar → info box; elsewhere the box is cleared.
- Bar drag 0x72440 while the button is held: n = (mx−x)/119×100 (torpedoes: tenths of 101 px); repair bars set +0x64 = +0x70×n/98 (marker ≤ level), power bars +0x34 = +0x38×n/98; reactor outputs only when undamaged; bar 0x821 (EPS) cannot be dragged. With DELEGATE on the simulation pulls everything back to Geordi's orders.
- BRIDGE → result 0; TACTICAL → space combat (0x80e90 / 0x827c4), shown as a notice for now (at the time; combat is connected since 2026-12-07). Esc → pause menu.

## Total Power box 0x7205a (argument ship+0x58)
Three columns, cleared (0x94,0xee)-(0xee,0x164): colour 0xd (blue in this palette) = ship +0xb8 (power asked for), 0x10 (red) = +0x90 − +0xb8 (pool left; "1799+" over 2400), 0x23 (green) = +0xbc (in use, scale 10380). Numbers are value/1.334 in font 0 above each column; bars are every other line upward from y 0x163.

## Info box 0x6d22c (font 0)
Rows cleared at y 0x18d (0xa9), 0x19d, 0x1a9, 0x1b5, 0x1c2 (0), 0x1d3 (0xa1). Name at (100,0x18d) colour 0xad. Damaged: "%3.4f minutes to repair" (+0x60/60) in 0xff. Else MAX CHARGE +0x38/1.334 MW, CURRENT the output (reactors: efficiency formula) MW, CHARGE TIME +0x38×(+0x40/291) sec, DISCHARGE +0x38×(+0x44/291) sec, "100% OPERATIONAL" in 0xa3; torpedoes show torps / loaded / 2.35 sec.

## Simulation 0x727c6 (runs on the bridge 0x616d9, computer 0x556ba, engineering, combat)
- 0x72df2 reactors: M/A (unit 34; ship words +0x5c output, +0x64 last, +0x68 timer, +0x6c flag/output %) and fusion (unit 33; +0x78, +0x80, +0x84, +0x88) every >145 clock: output = t×eff×level×(25 | 100) where eff = unit +0x78/100 and level = +0x30/+0x38 (above 0.95 boosted ×8 / ×16). Overdriving lowers efficiency (+0x78) with Geordi's reports (0x7435b); pool +0x90 += (out1+out2)/2 capped by the EPS grid (unit 32) strength.
- Per unit: types 5/6 0x73f02 (output follows +0x34), type 2 0x7382e (torpedoes cost 25 power each, ship +0xa0 left), type 13 only repairs, others 0x73afc (draw from the pool toward +0x34, give back via EPS), then 0x73452 repairs (+0x64 allocation, up to 5 per 0x123 clock from the pool). Sums +0xb8 (asked), +0xbc (in use), +0xdc..+0xe8.
- Every 0x5af clock 0x75d5e allocation: outside combat (and always with delegate off) it only sets the reactors' orders (unit 34 +0x98 = full×(+0x88/110), unit 33 from +0x6c). In combat with delegate on, 0x75adc → strategies table 0x1656a8 (ported later with combat).
- Life support (unit 23) falling: voices 0x5c/0x5d/0x5e at 50/25/1–2 %, 0 % → breach timer 0x16bc then game over (0x1fe).
- Delegate on moves each unit's +0x34 toward its order +0x98 (capped by +0x90) and repair allocations to full.

## Voices (table 0x164c4c, 0x14 bytes: channel, file, alt, next time, extra wait)
0x75090 plays when its own wait is over and the channel is free; next = clock + 0x5af + extra. 0x75383 plays at once while 0x164be0 = −1 (always outside special lists). Channels 0–7 are .VAC voices, 8+ .MAC effects (e.g. 0x6b breach.MAC). Delegate switched on: voices 6 then 9.

## Not done yet (as of 2026-12-06; combat since done)
Offline mode drawing (easy difficulty in combat: blinking box in the Total Power area), the TACTICAL screen, 0x75adc combat allocation strategies, the self-destruct countdown voices (0x210d8c), 0x7515c sounds when shields are raised, drains (+0x4c) from combat.

## Ship record (DAT_001896a8, 0xf8 bytes; 0x70513 creates)
+0 name, +0x20 units, +0x24 count, +0x4c space entity (combat), +0x50 kind, +0x54 allocation timer, +0x58..+0xbf power block (0x71eb4 init), +0xc0..+0xf7 sums. Units 0x9c bytes (defaults 0x162a28): +0x20 type, +0x2c diagram part, +0x30 strength, +0x34 charge target, +0x38 full, +0x40/+0x44 charge/discharge step, +0x48/+0x4c drain, +0x58/+0x5c timers, +0x60 damage, +0x64 repair allocation, +0x70 damage max (180), +0x78 efficiency, +0x88/+0x8c bar pointers, +0x90 limit, +0x94 repair order, +0x98 order.

## Save block 7 (0x8275a: 0x81ab1 writes, 0x81f3e reads)
08080808, 0x210dc0, 0x167f8c; if a ship: 0a0a0a0a, name, count, kind, power block, sums, per unit 14 ints and the two bar values; a0a0a0a0. Then 0b0b0b0b, 0x210d60, 0x210e94, 0x210d61, delegate, 0x1896a4+0x75, +0x74, 0x210d5c, b0b0b0b0, 80808080. Round-trips savegame.0 and savegame.2 byte for byte.
