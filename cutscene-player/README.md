# Cutscene player: A/B/C comparison

Plays the new cutscenes in two versions and the original film, at the same moment and with the film's sound.

- **A OURS**: this branch
- **B MAIN**: `raistlen007/OpenAFU`, `main` at 562ed8d (pull request #27), drawn by its own renderer (`afu-compare.dll`)
- **C ORIGINAL**: the film from your copy of the game

Windows, 64 bit, with OpenGL 3.3. Keep the whole folder together and start it with your game folder, CD drive or CD image:

    openafu-cutscenes.exe --game "D:\Games\A Final Unity"

Or put a file `openafu.ini` with the line `game=D:\Games\A Final Unity` beside the program. No game files are included.
Without them there is no sound, no original and no crew in the teaser.

| Key | |
|---|---|
| 1 / 2 / 3, Tab | A, B or C alone |
| Shift+1/2/3 | add or remove a version |
| V | all three |
| Space, Left/Right | pause, 1 s back or on (Shift: one film picture) |
| Page Up/Down | another film |
| M, F5, F11, Esc | mute, reload, full screen, list |

The models' authors and licences are in the README of each folder in `Enhancements/Models` and `Enhancements-other/Models`,
the programs' licences in `licenses`.

## Building it

With a second checkout (`git worktree add ../main 562ed8d`):

    cmake -S . -B build -DAFU_COMPARE_WITH=<that checkout> -DAFU_COMPARE_NAME=MAIN -DAFU_CUTSCENES_STANDALONE=ON
    cmake --build build --config Release --target openafu-cutscenes

Then copy `assets/Enhancements` of this checkout beside the program, and that of the other one as `Enhancements-other`.
Without `AFU_CUTSCENES_STANDALONE` the player reads both checkouts' own folders, so F5 shows a changed scene.
