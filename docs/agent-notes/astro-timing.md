# Astrogation autowarp timing — measured on the original (2026-12-06)

Measured with afu-dos-run (static build, run on the device VM: Study/em, run.sh, chunks of ≤35 s game time saved as states b.<ms>.state), real script flow from savegame.0: Riker "What are your orders" → "Set course for the Ruinore sector" (autowarp code 90090090, table 0x159f38 entry 18). Probes: 4828f, 5b678, 480d3, 5af61, 43772, 46566, 43197.

At 30,000 instructions/ms (openafu-emu.exe's speed, a 486 DX2-66):
- 0x4828f opens 241.989 s; astropnl.ast + "ACCESSING ASTROGATION CHARTS" (font 4, (0x50,0x8c), string 0x159db0) at ~242.05; astro.db 0x5b678, 0x480d3; "UPDATING RECORDS PER SENSOR LOG" (0x159db8, (0x49,0x8c)) drawn at ~242.67 and at once covered; 0x43772(1) + COURSE tab 0x4688e at 242.671 → about 0.62 s of loading message.
- Poll 0x437d3 (every 16 passes of the window loop) engages at 243.037 → 0.37 s after the course.
- 0x46566: lit ENGAGE (picture 70 = +0x118, drawn when 0x210259 == 1, the COURSE tab), then 0x43197(0x159e48 → fe000287.vac, 1): plays Picard's "Engage" and waits for its end (Esc ends it) before the warp film. Film at ~243.3 s at 50,000 ipms.
- At 50,000 ipms: open 241.507, course 241.916, engage 242.112 (all CPU work, scales with the emulated speed).
- A poked autowarp (memory writes instead of the script) skipped the visible loading because the place did not resolve; use the script flow for timing.

Native (commit f944835): loading message 620 ms (no polls, presses or astro.rac meanwhile), autowarp started after it, engage not before 366 ms, lit ENGAGE until the next press, voice wait before the film (blocks presses, Esc and hails).

Also fixed the same day: 0x44776 record marker 0x210310 (no second destination record when the autowarp engages), sensor list rows at the row windows' corner (0x608f1, no inset; truncation 0x16824 to 0x122 / 0xd0).
