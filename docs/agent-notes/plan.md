# OpenAFU plan (drafted 2026-11-28)

(Historical: the original plan. Where the project actually went is in hybrid-engine-plan.md, native-migration.md, away-screen-native.md and combat-port-plan.md.)

Goal: an open-source SDL3 engine that runs Star Trek: A Final Unity completely from the user's original files, behaving exactly like the original, and structured so others can build enhancements on it.

## Principles
1. **Decompile once, in bulk, offline.** Ghidra headless plus the local koboldcpp model process the whole executable in one overnight run. Claude never reads raw decompiler output in bulk, only the per-subsystem index and the specific functions being implemented.
2. **Do not decompile what is already known.** File formats are covered by discully's Python parsers; trigger/conversation structure by fuzzie's C++. Ghidra is for the logic nobody has documented.
3. **Exactness is tested, not assumed.** Every subsystem has an automated comparison against the original (see Oracles).
4. **Study material stays out of the repo.** Decompiler output lives in a study folder (as with KA-Study). The repo holds only freshly written code and format docs. No game data is ever shipped.

## Where decompilation is needed
- Not needed: VAC/MAC/RAC audio, SPR/SPT sprites, IMG/SCR backgrounds, FON, palettes, 3DV/MTL models, astro data, most of BST layout (discully), FVF container (MultimediaWiki, fuzzie).
- Needed: the BST block/command interpreter (exact semantics of every command), trigger evaluation, conversation state, walking/pathfinding and sprite scripting, away-team inventory and tricorder/phaser logic, bridge stations (engineering power, computer, astrogation, transporter), tactical combat (3D software renderer, physics, AI, damage), SAVEGAME layout, timing and random number use, the unsupported sprite/font/menu variants, and the FVF decoder in PLAYER.OVL.

## Oracles (how "exact" is proven)
- **Golden assets**: run discully's converters once; the C++ loaders must produce byte-identical PNG/WAV/JSON.
- **Savegame diff**: the original SAVEGAME is a full state dump. Load the same save in the original (DOSBox) and in OpenAFU, perform the same action, save, compare. This is the cheapest and strongest check for game logic.
- **Frame diff**: the game logic renders to the original 640x480 8-bit framebuffer; screenshots are compared with DOSBox captures.
- **Save compatibility**: OpenAFU reads and writes original saves, which also lets testing jump to any point in the game.

## Architecture (for extensibility)
- C++20, CMake, SDL3 fetched at build time, no other mandatory dependencies. Windows builds produced by CI as a portable zip (no installer); runs windowed or borderless.
- `afu-formats`: loaders only, no SDL. Usable by tools and modders on its own.
- `afu-game`: deterministic game logic and script interpreter, fixed original tick, headless-capable (this is what the tests drive).
- `afu-platform`: SDL3 video, audio, input, filesystem.
- Enhancement seams from day one: renderer interface (original paletted framebuffer in, anything out: scaling, filtering, later hi-res or 3D replacements), overlay filesystem (loose files override originals), named script-command table (new commands can be registered), config file. Original behaviour is the default; every enhancement is an option.
- Licence: GPL-3.0-or-later proposed (allows reusing fuzzie's LGPL 2.1+ code; discully's code has no licence, so reimplement from knowledge or ask the author). User to confirm.

## Steps
1. **Setup and bulk decompile (1 session + overnight local run).** Create repo and skeleton. Parse the LE in STTNG.OVL and PLAYER.OVL; load into Ghidra with an LE loader and Watcom conventions. Identify and exclude Watcom runtime and third-party sound/DOS-extender library code by signature. Seed names from strings, asserts and fuzzie's command names. Check the demo disc and all OVLs for leftover debug info. Then the koboldcpp pass (reuse the KA-Study local-ai setup): names and one-paragraph summaries per function, bottom-up through the call graph, uncertain ones flagged. Output: one index file per subsystem. Also run discully's converters to make the golden assets.
2. **Data layer.** `afu-formats` for every file type, checked against golden assets. Decompile only for the known gaps.
3. **Shell slice.** SDL3 window, palette framebuffer, audio mixer, fonts, cursor, menus, FVF playback: boot to main menu and intro, frame-matched.
4. **Script interpreter and away missions.** BST command interpreter, triggers, conversations, walking, inventory, written from the Ghidra functions for each command. Savegame-diff tests per command. Target: first away mission start to finish.
5. **Bridge and ship systems.** Bridge stations, computer, astrogation, engineering, transporter, then tactical combat (largest decompile-dependent piece; software 3D renderer reproduced exactly).
6. **Save/load and full-game parity.** Original save read/write, then a full playthrough comparison using saves at each chapter.
7. **Release.** Format and modding docs, contributor guide, CI builds, first enhancement options (scaling, borderless) as examples of the seams.

Steps 4 and 5 can overlap once step 3 exists. Each step ends with something runnable.

## Token budget rules
- Local model does: naming, summarising, grouping, first-draft struct layouts. Claude does: architecture, reading the exact Ghidra C for the function being ported, writing engine code, reviewing flagged items.
- One subsystem per session; each session starts from the subsystem index, not from the binary.
- Findings are written to project docs as they are confirmed, so no session re-derives them.

## Open items (as of 2026-11-28)
- Size of the job is unknown until step 1 counts game functions after library code is removed.
- Earlier converter runs were blocked by the session permission check; the OpenAFU folder must be connected for step 1.
- Confirm licence and where the repo lives.
