# OpenAFU decompile status (updated 2026-12-05)

Everything is in `OpenAFU\Study` (study material; never goes in the public repo).

## What exists
- **Ghidra:** `tools\ghidra_12.0.1_PUBLIC` + `tools\jdk-21.0.13.1+2`.
  - Portable Linux builds, run headless from the Claude session VM (not Windows programs, nothing installed).
  - LE loader extension: yetmorecode/ghidra-lx-loader v12.0.1.
- **Compiler spec** `x86watcom.cspec` (id `watcom`): stack-based caller-cleans (`__cdecl`) by default; `__watcall` (EAX, EDX, EBX, ECX) available for register-based library code.
- **`tools\scripts`:**
  - Ghidra scripts: FindFuncs.java, ParamId.java, ExportAll.java, DumpAsm.java, DumpMem.java (dumps byte ranges of the original binary for emulation), ApplyKnowledge.java.
  - Python: build_index.py, make_golden.py, make_golden_sprites.py, make_named_decomp.py, make_readable_decomp.py.
  - disasm.py (capstone): needs /tmp/code.bin; usage `python disasm.py ADDR:LEN`.
- **`ghidra_project.tar` / `ghidra_project_named.tgz`:** the Ghidra projects. Unpack to local disk in the VM (/tmp).
- **Decompiled code:**
  - `decomp\sttng\<addr>.c`: 2,444 functions, raw Ghidra output.
  - `decomp\sttng-named\`: verified names and script structures applied in Ghidra.
  - `decomp\player\`: 132 functions.
- **`decomp\sttng-readable\` (2026-12-02):** made from `sttng-named` by `make_readable_decomp.py`; local variables and parameters renamed from the round-2 local-AI proposals (5,614 renamed, 577 skipped); each function carries its AI guess as a comment marked NOT verified; checked names from `index\verified_names.tsv` replace FUN_xxxxxxxx at 254 call sites. Re-run after adding verified names.
- **`index\`:** functions.tsv, modules.md; verified_names.tsv (95 names; backup verified_names.backup-2026-12-02.tsv); functions_proposed_names.tsv (round-1 local-AI names, leads only).
- **Local-AI naming:** round 2 results in `local-ai\results2\` (1,728 proposals). Quality check against 16 known functions: 5 right, 6 vague, 2 "unknown", 3 wrong despite "high" confidence. 213 names given to several functions. Rule: use only variable names and summaries as marked hints; function names count only once checked. Another naming round with the same model is not worth it.
- **Local-AI compile fixing (2026-12-05):** `local-ai\fix\in\` (701 converted functions with compiler errors), `run_fix.ps1`, `4 - Fix test (10 functions).bat`, `5 - Fix overnight (compile errors).bat` → `fix\out\`. See native-migration.md, "Machine-converted functions".
- **`golden\`:** sprites_pixels.tsv, bitmaps.tsv, textures.tsv, records.tsv, screenlist.txt, maps.txt, phaser.txt, conversation.txt etc. Authoritative, from running the ORIGINAL code in an emulator. Not in the repo.
- **`build\`:**
  - Dumps of the original code and data (sttng_code.bin, sttng_data.bin; never commit).
  - Emulator scripts, the `*_vectors.py` generators and their outputs.
  - Source snapshots `engine\engine_src_vNN.tgz` (latest v58 at that time; later up to v92), built on the device VM with `Study\build\mk.sh NN` into /tmp/eng/afu-run-NN.
  - `lift\`: converter (`lift.py`, `lift_shadow.py`, `shim.h`, `shim_guest.h`), harness glue (`natives_lifted.cpp`, `mk_lifted.sh`, `make_lifted_units.py`, `make_fix_inputs.py`), results `out_shadow-2026-12-05.tgz`, `shadow-results-2026-12-05\`.
  - `states\`: combat.state, last.state (the maintainer's snapshots).

## Repo
- https://github.com/raistlen007/OpenAFU (GPL-3.0-or-later, public).
- **Never push or publish without the maintainer's express permission** (2026-12-05). Any branch pushed to the public repo is public and triggers CI.
- Releases: v0.1.0-alpha and v0.1.1-alpha are published. The draft v0.1.2-alpha (game-clock search) was not released, at the maintainer's decision.
- The code on main has since gained: Sound Blaster IRQ take-back on ack/reset; the voice-line watcher in openafu-emu.log ("voice …" lines; F12 writes the game's sound list); the shadow harness with rand/Random/ZipFind.
- **Unpushed local commit (2026-12-05):** script layer in the live game (EvaluateCondition + 4 small executors under the shadow harness), shadow robustness (native writes outside the game's memory), voice-watcher slot count. Saved as `build\engine\unpushed-2026-12-05-script-layer.patch` and in `engine_src_v58.tgz`; unit tests pass. Test build `OpenAFU-test-2026-12-05\openafu-emu.exe` (MinGW cross-build from the session, not CI/MSVC).

## Progress
- **Conversation store and runner** done (not the whole module): `src/game/conversation/store.cpp`, `step.cpp`; store 600 sequences, runner 220 generated sequences (150 kept in `tests/vectors/step.txt`), 0 mismatches. CHECKED ON GENERATED FILES ONLY. NOT ported: the replay text and playback helpers (0x9cfb2, 0x9d5f6, 0x9d470, 0x9d4bc, 0x9d57c), and the file I/O side of 0x9d98f. Docs: repo `docs/engine/conversations.md`.
- **Data layer:** palette, backgrounds, audio, sprites, fonts/cursors/menus, textures/materials/models, object script records (2,561 files). All byte- and bit-exact against the original.
- **Loaders done**, each checked against the original routine run in an emulator: world screen lists (0xa0da4), phaser/icon/movie maps, phaser data (0xa06b9), options.dat, conversations (0x9c05f). Docs: repo `docs/formats/`. Tests: `afu-format-tests`, `afu-golden-tests`.
- **Script layer COMPLETE** (condition evaluation, all 13 result executors, alter object operations, runners and dispatcher, Execute 0xa92ee, Delay 0xaa8fa, event queue 0xaa4bf, object setup 0xa7eac), verified by differential emulation with 0 mismatches. **Connected to the live game so far (as of 2026-12-05):** EvaluateCondition and the beam-down/trigger/planet/encounter executors. Details: `interpreter-notes.md`, repo `docs/engine/script-records.md`, `docs/engine/events.md`.
- **Sound and voice path (learned 2026-12-01):** TalkSay 0xafd5f → VoiceFileName 0xb04fb → DialogShow 0x1e3d0 → ResourceExists 0x215b4 / SoundLoad 0x21f54 / SoundPlay 0x22350, then up to 100 rounds of SoundQueueService 0x234a4 + SoundIsPlaying 0x225b8. SoundStartInSlot 0x2322c: 4 HMI mixing slots (free-slot stack 0x20ef20, count 0x20ef28); with no free slot a sound stays queued (state 3). SoundQueueService drops a queued sound when one with the same name is playing. ResourceOpenSlot 0x1636c: at most 30 open resource files. HMI plays one continuous 16-bit 22,050 Hz stream and mixes in software. Battle callouts: resource manager via 0x22708/0x22828; engineering callouts (cm_*.vac) from 0x75451 (engineer/audio.cpp).
- **Per-routine recipe:** read `decomp\sttng\000xxxxx.c` AND the disassembly; port; write `tools/verify/<name>_vectors.py` (templates: maps/phaser for loaders, execute/setup for engine routines, queue for re-entry, store for global pools, step for many UI services); commit vectors and a test. Pre-zero memory; generators run from `Study\build`.
- **Emulator lessons:** fresh Unicorn after a crashed run; hook sscanf (0xb5935), strlen (0xb14e0), strcpy (0xb14f9), memcpy (0xb2829), sprintf (0xb0b03) in Python; load sttng_data.bin when format strings matter; never write generated code twice at one address; the file loader (0x2160c) returns the file followed by its name and a zero; Unicorn's instruction limit stops quietly; a file just written to /mnt/user-data/outputs can be committed stale (use a new filename).
- **Known original quirks, kept or noted:** condition location quirks; trigger "byte != -1" always true; path slot counter uninitialised (port starts at 0); react null-object reads skipped; scrn/obj record id -1 hangs the original (port reports an error); icon.map's final 0x1a line becomes an empty entry; phaser.map's last id comes from a line followed by the file name; setup's region_disable branch unreachable; store's savegame part writes stale heap pointers (port writes zero); the conversation reply always speaks the FIRST reply text; 0xfb/0xfc turn-line voice arguments are uninitialised (never used by real data).

## File kinds still without a loader (as of 2026-11-28/12-05)
Port each one together with the code that uses it: terminal t_XXYY00.bst (0xb0644, call-trace oracle); ast_stat.dat (0x42f76); levels/advice/trigger .dat; .db (astro 0x5b678, astromap, computer 0x5760f); .ast (0x4828f, 0x48ec6, 0x55723); .rm/.pic; .mac; st*/sl*.scr polygons; ship data (.bin tactics, .pc1-6, .3dr, .dmg, .mtr); savegame, FVF video, sprites.lst, list, compstat, credits .txt, worlname.bst, w_XXcon.bst. (Many of these were done in the native ports from 2026-12-05 to 2026-12-07; see the other notes.)

References: discully `Existing material\afinalunity-master\AFU\*.py` (has unknown fields; prefer the original-code oracle) and fuzzie `unity-master`.

## Next (as of 2026-12-05; mostly superseded by later work)
1. Silent voice lines (1 in about 50, replay works): waiting for the maintainer's openafu-emu.log. Seen headless 2026-12-05: engineering callout cm_275.vac loaded via 0x22708 as a queued sound and unloaded on the next update (0x75451) because SoundIsPlaying is false for a sound that never got a mixing slot; probably the original's own behaviour when all 4 slots are busy (the log now prints free slots).
2. ~~Snapshot restore at scene changes~~: no longer reproduces (2026-12-05), see native-migration.md.
3. Overnight compile-fix answers: compile, register, sweep (native-migration.md).
4. Naming: check function names area by area as they are worked on; add to verified_names.tsv and re-run make_readable_decomp.py.
5. Around the core: object load/find 0xa908e + 0xa7a3b and newobj/diff.cpp; screen change 0xa139a; trigger walker 0xa64e4; walking 0x3c405; region lookup 0x3fa61.

## Session VM notes
- Two VMs:
  - **Cloud container:** repo, git, cmake, Python 3.12, Mesa + xvfb for OpenGL tests. It cannot see user files.
  - **Device VM (device_bash):** sees OpenAFU; Python 3.10 (`pip install --user capstone` works; /tmp is wiped between sessions), g++ 11, no cmake. `Study\build\mk.sh N` also compiles src/game.
- Game files over the folder mount are slow (about 35 s per headless run for file access alone). Copy `Extracted\Game` to /tmp/gd/Game once (about 3 minutes, `cp -rn` in two calls) and pass it as the first data folder. /tmp has about 2 GB free; delete /tmp/lift_all/chk/c_*.cpp after compile checks. Deleting in the OpenAFU folder is not permitted by default (overwrite instead).
- Loading a savegame headless: start from a bridge state (save one with AFU_EVENTS "ms:v"), Esc, click LOAD (205,265), a row (y = 68 + 21 × row), LOAD again. The maintainer's saves: OpenAFU-test\save\savegame (row 1 Gatekeeper away mission, row 3 Chodak scene).
- Background processes die when a device_bash call ends; keep steps under about 3 minutes.
- Moving files: device_commit_files (cloud → device; new filenames or force=true) and device_stage_files (device → cloud).
- **Windows test builds without CI:** in the cloud container `apt-get install mingw-w64`; toolchain file with the -posix compilers and `-static -static-libgcc -static-libstdc++`; `cmake -DAFU_BUILD_TESTS=OFF`, `make openafu`, strip. Only system DLLs needed.
- Git: tags cannot be pushed from the session. A `release/<version>` branch makes a draft release through CI, and the maintainer publishes it. Pushing at all needs the maintainer's permission.
