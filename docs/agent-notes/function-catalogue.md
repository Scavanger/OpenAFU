# Function catalogue — where the decompile knowledge lives

Updated 2026-11-29 (evening: naming pass step 1).

## Where it is (the maintainer's PC, `OpenAFU\Study`)
- `index/verified_names.tsv` — confirmed function roles (address, name, notes). ~80 lines. Master list.
- `index/engine_port_names.tsv` — 50 names from the OpenAFU engine port (script loader/parsers/executors, object ops, screen/conversation loaders), each backed by the function's own strings or the verified port.
- `index/names_applied.tsv` — every function that now carries a name in the named Ghidra project (155).
- `index/functions.tsv`, `functions_proposed_names.tsv` — full list with local-AI round-1 names (unverified).
- `index/modules.md`, `blocks.tsv`, `player_functions.tsv` — module map.
- `decomp/sttng/` — original 2444 decompiled .c files (unchanged); `decomp/player/`.
- `decomp/sttng-named/` — same 2444 functions re-exported after applying names and types (readable).
- `ghidra_project.tar` — original Ghidra project (unchanged). `ghidra_project_named.tgz` — project with names and structures applied.
- `tools/scripts/ApplyKnowledge.java` — applies the name lists and the structure types (GameObject 0x108, Condition 0xd0, SubCondition, ScriptContext, AlterRecord, CommandRecord, GeneralRecord, ResultHeader) and parameter types. `tools/scripts/make_named_decomp.py` writes decomp/sttng-named.
- `build/lift/` — Python prototype host scripts.
- (Later: `docs/combat_port.tsv` in the repo lists the ~500 functions reachable from combat; see combat-port-plan.md.)

## Naming pipeline
1. (done) Verified names + script-system structures applied; re-export. Ghidra headless runs in the cloud workspace in ~1 min (the device VM kills long background jobs); needs the user's x86watcom.cspec (copied from Study/tools/ghidra).
2. (ready) Offline round 2 on the local model: `local-ai\3 - Round 2 overnight (names and variables).bat` → `local-ai\results2\` (function + variable names, bottom-up, verified names as ground truth).
3. (next) Review round-2 results (spot-check, engine probes AFU_PROBE / stack listing to confirm), move confirmed ones into verified_names.tsv, apply variable names with a Ghidra script, re-export.

## Backups
- `OpenAFU\Backups\study-backup-2026-11-29.tgz` (index, decomp, ghidra project, lift scripts), `study-index-before-naming-2026-11-29.tgz`.
- Still only on the one PC — an off-PC copy is recommended.

## Why optimizing doesn't endanger it
The engine runs the user's original STTNG.OVL; nothing in Study is read or changed by the engine. Native replacements are new code in the repo, keyed by the original addresses listed here.

## Key verified names (selection)
| Address | Name | Role |
|---|---|---|
| 0x358e7 | TimerISR | IRQ0, counts game clock 0x159554 (72.8 Hz) |
| 0x343ee | ScreenFlushDirtyRows | copies dirty rows to screen |
| 0x17fd0 | FilmSync | film frames vs sound position |
| 0x10265 | SaveGame | 9 blocks from table 0x102a60 (no away-team block) |
| 0x23b58 | PlayAnimationAndWait | used by "general" results (e.g. orchestrion chants) |
| 0xa26ec / 0xa27a7 | RunEntries / RunResults | script entry/result runners |
| 0xa5939 | EvaluateCondition | condition evaluator (ported) |
| 0xa28e6.. | ExecAlter .. ExecEncounter | 13 result executors, table 0x1683ec |
| 0xa92ee | ObjectExecute | run an event on an object |
| 0xa908e | ObjectFind | id -> GameObject* |
| 0x2115b8 | (data) world structure pointer | +0x20 screen, +0x24 world/sector, +0x30..0x38 pending beam |

Rule going forward: every function identified while working on the engine gets a line in `verified_names.tsv` in the same session.
