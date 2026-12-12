# Combat integration — "connect it" (2026-12-07)

Goal (the maintainer): native combat in openafu-away instead of the "Tactical" notice. Rules: commit locally only, never push/publish without the maintainer's express permission; nothing to players until it works perfectly.

## Status: connected (commits up to "Combat sounds on the engine's mixer…")
Test build: `OpenAFU\OpenAFU-test-2026-12-07\openafu-away.exe` (same ini and saves as 12-05).

- **Arena from nothing** (`space::build_arena`, src/game/space/arena.cpp): STTNG.OVL relocated (`afu::relocate_le`, now in afu-formats; the DOS loader uses it), screen library (640×480, row table 0x150350, dirty 0x151380, clear colour 0x1041b0 = 0xd), FONT0..9 (0x1052fc), STANDARD.PAL upper half, engineering panel [0x1896a0] (+0xac delegate), combat record P [0x1896a4] (+0x75 auto weapons, 0x16642c), the Enterprise via native make_engineering + ShipSystems (units minus bar pointers +0x88/+0x8c, power block minus words 6/13/17, bars 0x161364, 0x210d40..0x210e94, voice times 0x164c4c), world record [0x2115b8] synced with ScriptHost::world_bytes (pointer fields +0xc, +0xd0 kept), travel record [0x210764] from the astro save block, warp films 0x159ebc. `read_back` returns the ship and settings. Validation: afu-combat-host with `AFU_BUILD=STTNG.OVL` gives frames identical to the snapshot run.
- **Session** (src/platform/combat_screen.*): combat on its own SDL thread (64 MB stack) taking turns with the main loop. Waits: Frame, Engineering (the engine's own room; TACTICAL returns, BRIDGE leaves), Conversation (view_talk on the bridge, 0x63278/0x635fb), Film, Done. Exit codes: 0 bridge, 9 engineering, 1 transporter, 10 holodeck, 0x104 autowarp → astrogation, (n<<8)|0xfe end game. Esc quit box YES ends the program.
- **Ported this round**: all panel handlers (buttons.cpp: 289de, 28a66, 28aef, 293d0, 791b3 self destruct, 79251, 792a0 shields, 796c8/796e9/7970f weapons, 797b8 speeds, 798b1, 798ce engage, 799fe/79a9b/79b53 tactics menu, 79e7c HAIL + 769ad, 79fb9); 7e500 start_tactic; warp.cpp 8e8c1 warp out (viewer scene with cheap.pic + viewscan/viewscr/vwwarped.spr), 8ef28 autowarp out, 4f7ec; host: 63278 conversation shell, 19dc1/1a1c6 films (movie.map), 1bdea, 237a0, 23940 fades (screen shown again while waiting on the clock), 9a660, 5b1f0, 330a9/330b6/32b99, 978e4 quit box (EXIT.MRG), sprite windows 23ce6/124b8/20d30/1be4d/24090/240f2 on away::Room/SpriteBank (loader-based bank), sounds 21f54/22708/22350/22474/225b8/221b8/22828/22ce4/234a4 on SdlSounds.
- Test hooks: openafu-away `AFU_ENCOUNTER`, `AFU_COMBATCLICK="ms,x,y;…"`, `AFU_COMBATSHOTS="prefix:ms,…"`, `AFU_MONO`; afu-combat-host `AFU_BUILD`, `AFU_KEYS="frame:hexkey"`, `AFU_CALL="frame:hexaddr"`, `AFU_FNPTRS`.

## Still to do
- **F1 in combat (0x97e30)**: the combat options / key reassignment screen (space\help.cpp: 98042 init, 98384 loop ≈1130 instructions, 996e9 end; detail, Gouraud, textures, keys, writes savegame\options.dat). Not ported: F1 logs "routine 97e30 not supplied".
- Shadow checks of the new ports against the original (they were checked by reading and by runs, not yet in the emulator's shadow harness).
- A real encounter played start to finish in openafu-away (tests so far: tactical with and without an enemy, hail, shields, engineering and back, warp out, quit box, leaving to the bridge).
- 0x6372c (the other viewer conversation, not reached from combat).

## Added later on 2026-12-07 (after the maintainer's first test)
- DELEGATE slider: set at the start when `[P] == 0` (as the original, 0x6b8c6); `0x16642c` is left as loaded (-1) so the difficulty logic sets P+0x75.
- Encounter number: the script's combat requests (kinds 0xa/0xb/0x10/0x11) put the encounter number in `host.ship->encounter` (0x167f8c) before combat starts, so the enemy spawns. Unverified end to end; see HANDOFF-combat-bugs.md for the bugs the maintainer found afterwards.
