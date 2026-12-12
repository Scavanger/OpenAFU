# Lifter proof (one session, 2026-11-28)

Question: can Ghidra decompiles be turned into compilable C++ automatically and checked against the original, so the whole game does not have to be hand-ported function by function?

Verdict: partly. Lifting is fast and cheap. Verification and readability are the bottleneck, and neither is solved. This does not support a "10-20 sessions" estimate; I cannot derive one from these numbers.

## Bar (set while running, not recorded before the results)
"Good" = at least 60% of functions match the original on all vectors with no hand edits, by count and by bytes. Result: easy modules 45% by count and 22% by bytes (strict), random sample 12% and 3%. Not met.

## What was built (local only, `Study\build\lift`, nothing pushed)
- `shim.h`: flat-memory shim, 32-bit guest pointers on a 64-bit host (`gp<T>`), locals in a guest stack frame, Ghidra pseudo-ops.
- `lift.py ADDRS`: Ghidra .c to C++. Names come from verified names (authoritative) and high-confidence local-AI names (guesses, accuracy NOT measured; not marked in the output yet). Address always in the name. Calls outside the set become replayed external calls.
- `oracle_gen.py`: runs the ORIGINAL code in Unicorn on random argument vectors, records external calls (address, args, return, memory writes), EAX, memory diff.
- `driver.cpp`: replays that against the lifted code, compares call trace, EAX, memory. Stack addresses and equal non-empty string pointers count as equal.
- `build.py`, `mod_run.sh`, `report.py`: per-function compile, whole-module run, strict report (all vectors pass, at least 10 vectors, at least 80% instruction coverage, every in-set callee compiled).

## Results
Easy sample (3 modules chosen for few external callees: newobj/loader, lib/resmgr, objects/awaycurs+regions; 64 functions):
- compile 53/64 (83%), by bytes 59%
- strict match 29 (45%), by bytes 22%; loose match (all vectors pass, any count) 43
- 8 had no usable vectors
Random sample (100 functions, 20-1500 bytes, whole game, seed 5):
- compile 48/100 (48%), by bytes 37%
- strict match 12 (12%), by bytes 3%; loose match 21
- 64 had NO usable vectors (random args crash the original; they need real structures)
Speed: lifting 100 functions 4 s; compile check 70 s; recording the original 70 s.

## Failure classes
Compile (fixable with shim/lifter additions, not yet done): goto labels left undefined (LAB_), `code` function pointers, CONCAT11, SQRT, undefined6, `_DAT_` names, switchD_ labels, pointer stored into an int variable, casts between pointer types.
Behaviour (found by the check): Ghidra emits `""` for a data pointer (0x9e025); float functions mismatch on call args (x87 returns, longdouble); two resmgr functions (0x215b4 EAX, 0x2175d memory) and the 0x9e025 memory diffs are NOT diagnosed yet.
Verification gap: functions that need real structures (UI, sprites, away team, most of the game) cannot be driven by random args. They need hand-built fixtures, which is the same work the hand ports needed. That is the real cost, and the lifter does not remove it.

## Checker limits (known)
- External-call args are compared only up to the count the lifted call supplies, so args Ghidra dropped can pass silently. The binary is caller-cleanup; a static check from `add esp,N` after call sites would fix this and was not done.
- A function whose callee did not compile passes if the callee is never reached (0x9e983 passed with callee 0x9e2d1 stubbed). The strict report excludes these.
- The "about 37% of frame functions drop args" figure rests on about 100 functions and is unverified.
- Scene-level testing (comparing whole screens against the emulator) was not tried.

## Readability
Lifted code reads like renamed Ghidra on a flat memory block (`*param_1 = *param_1 + 2`, `local_14 = local_14 + -1`). It does not meet the requirement that others can understand the code. The hand-written ports (e.g. `src/formats/records.cpp`) use real types.

## What it is good for
Leaf and data code (resource manager, loaders, math) lifts and verifies quickly. Use it as a test reference and for parts nobody will modify, not as the main route to the game.

## Next measurement if continued
Add the cheap compile fixes, re-run the same 100 functions, then try one scene-level check (one screen) to see whether fixtures can be shared across functions.

## Decisions for the maintainer (made later: the hybrid route, see hybrid-engine-plan.md)
1. Adopt as the main route, use selectively, or drop.
2. If lifted code is kept: public `src/legacy/` layer or local test oracle only.
