# Tricorder screen (objects/tricord.cpp) — native, checked pixel for pixel

Implemented in `afu/away/tricorder.h` + openafu-away (commit 0b4ecbc, local). Compared with the original (Gatekeeper save): the screen, page down/up, and all nine conversation records are pixel-identical (only the pointer differs).

## Opening
- Look mode, nothing in hand, click the tricorder (0x7001) item → 0x4158d(sector, 0x8000).
- TalkSay text "~n" (after the "1" token) → 0x4158d(sector, n) (0xafd5f). Found in object scripts of sectors 2, 3, 4 (e.g. o_020f0a "1~11").
- 0x4158d(sector, r): list = computer readings with id/10000 == sector (newest first). r == 0x8000 → show list[0]; else for k = 9..0, id = sector*10000 + |r|*10 + k in the readings table → 0x4132a adds it (0x5760f: clears its two "new" bits, inserts at the front) and shows it. r < 0: no screen.

## Data
- computer.db: u32 count, u32 offsets[count+1], data at (count+1)*4+4; entry: five u32 (+4 name, +8 heading, +0xc text, +0x10 picture u16 w, u16 h, pixels), offsets from the data start.
- Readings table 0x15a288 (35 × {id, seen entry, shown entry}), e.g. 50000 → 242/244 ("Mission Objective").
- Save block 0 (0x574ee): 0x21c bytes of computer +300: 0x100 bytes of bits, u32 count, (u32, u32 id) pairs.
- Text (0x56d4e): heading then text, cut at (width−8)/8 = 26 characters, back to a space; "\r" ends a line.
- B side: conversation record (replay list 0x2114f0, newest first) via 0x9d5f6: records of 6 bytes (world, conversation, situation, response id, speaker, reply) → "Name: response" (speaker < 0x10 crew name, else "Chorus") and "Responder: reply" (response +0x34, 0x20–0x30 / 0x30–0x40 minus base; unknown → leading space), trailing "@…@" voice cut; (byte, 0xff, text) plain lines. Wrapped in font2 at 206 pixels; each line end leaves an empty line. "No available conversations." when empty.

## Screen (windows 0x40d2c, relative to the device at (115,0), device = tricord.spr animation 0)
- Buttons (newwins 0x1c959: normal / pressed / disabled pictures, disabled = window +0x15 bit 0x10): page up (0x30,0x76) mrg 3/4/2, page down (0x30,0xc0) 6/7/5, reading back (0xb3,0x145) 9/10/8, forward (0x103,0x145) 12/13/11, RESUME (0x100,0x1b3) 14/15 (closes), A/B switch (0x31,0x12a) pictures 0/1 (beep14.mac). Clicks: softbop.mac.
- Text window (0x79,0x61)-(0x157,0x11f): black, lines at +4, +8 then every 20, 9 per page; a picture centred first, then the text 6 lower, first page shortened by (h+0x16)/20 lines. Page down moves by the first page's lines then 9; page up recounts whole pages of 9 (original quirk).
- Numbers (font3, centred, +3 down): page (0x32,0xa5), pages (0x32,0x104), reading (0xe2,0x149), readings (0x14e,0x149).
- Pointer: arrow while open.

## Not done
- The original sometimes leaves a button's picture stale after a page change (repaint quirk) — not copied.
