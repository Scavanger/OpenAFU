# OpenAFU: existing online resources (found 2026-11-28)

## Downloaded to OpenAFU\Existing material
- afinalunity-master\ (discully/afinalunity, https://github.com/discully/afinalunity)
- unity-master\ (fuzzie/unity, https://github.com/fuzzie/unity)
- The two source zips are still there too (deletion is off by default; safe to delete by hand).

## Tools and docs
1. **discully/afinalunity**
   - Python extractors. Scripts: afu_to_png, afu_to_json, afu_to_wav, afu_to_gltf (3D models), afu_astro, afu_subtitles, afu_objects, afu_scan_all (edits SAVEGAME in place; do not run on originals).
   - AFU\ module: about 7,000 lines of parsers (Audio, Background, Binary, Block, Computer, Cursor, Font, Graphics, Image, Map, Menu, Palette, SaveGame, Sprite, Tactic, Terminal, Video, World, Astro*). Effectively the format documentation, in code.
   - Needs Python 3.12 or newer (nested same-quote f-strings; 3.10 gives a SyntaxError). On 3.12 audioop is built in; audioop-lts only exists for 3.13+. Needs Pillow; pygltflib only for glTF. One stray `from matplotlib.pylab import block` import exists in one file.
   - Code reviewed 2026-11-28: no network, subprocess, exec/eval or delete calls. It only reads game files and writes PNG/WAV/JSON/glTF.
   - Known gaps: some sprite/font/menu formats unsupported; FVF video unverified; BST object and SAVEGAME fields partly unknown.
   - **Licence: no LICENSE file.** Ask the author before copying code into OpenAFU, or reimplement from the format knowledge.
2. **fuzzie/unity**
   - Experimental, non-functional ScummVM engine in C++ (object, computer, trigger, conversation, data, graphics, screen, viewscreen, sprite, sprite_player, fvf_decoder, sound, bridge).
   - **Licence: source headers say LGPL 2.1 or later.**
   - Best source for how triggers and conversations work.
3. **MultimediaWiki: FVF** (https://wiki.multimedia.cx/index.php/FVF): cutscene container layout.
4. **dmuth/tng-a-final-unity-extract-audio**: Docker wrapper around discully's scripts. Not needed.

## Not found
- No complete script/bytecode documentation (trigger.dat, compstat, advice index structure). fuzzie's C++ plus Ghidra on the original executable would fill this in.
- No working open engine.

## Local game material (inspected 2026-11-28)
Location: OpenAFU
- ExoDOS zip 1 (45 MB): documentation only (Official Strategy Guide, Technical Supplement, Install Guide, manual PDFs, video).
- ExoDOS zip 2 (782 MB): installed STTNG folder (v1.01a, Aug 1995), the 757 MB CD image (bin/cue, MODE1/2352), and a separate demo disc.
- Extracted\CD: the bin/cue. Extracted\Files: 82 files from the CD (27 FVF cutscenes, STTNG.ZIP, STTNGINS.ZIP, installer). Extracted\Game: STTNG.ZIP unpacked, 14,647 files, 561 MB. Extracted\Install: STTNGINS.ZIP contents. Extracted\_to_delete: 6 empty junk files from a failed first extraction attempt (delete by hand).
- File counts in Extracted\Game match discully's FILES.md exactly: 10,182 VAC, 103 MAC, 69 RAC, 666 SPR, 9 SPT. Also 3,003 BST, 197 IMG, 153 SCR, 10 FON, and 3D data (49 3DV, 55 MTL, 9 3DR, 9 MTR).
- Executable: STTNG.EXE is a 24 KB launcher. The game is STTNG.OVL (2 MB): Rational DOS/4G stub with an LE executable appended (LE signature at offset 0x38194), Watcom-built. PLAYER.OVL and MEMCHECK.OVL are built the same way. Ghidra: LE loader extension plus Watcom calling convention.

## Status (as of 2026-11-28; since done)
- discully's converters were run later to make the golden assets (see decompile-status.md, "golden").
