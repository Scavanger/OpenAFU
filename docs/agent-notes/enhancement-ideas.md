# Enhancement ideas (original-game limitations to improve natively later)

## Save games keep away-team selection and inventory order (noted 2026-11-29)
- Original behaviour: SaveGame (0x10265, adminmnu.cpp) writes 9 blocks from table 0x102a60 — computer, astro, movie, regions, conversations, sensors, object diffs, space, loader. There is no away-team block.
- So after loading, the active character resets and inventory is rebuilt from object ownership (object order), not the order the player had.
- Enhancement: a native extra block (in OpenAFU's own side file next to savegame.N, so saves stay compatible with the original) recording the active character and inventory order, restored after load.
