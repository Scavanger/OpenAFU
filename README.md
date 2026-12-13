# OpenAFU

**An open-source engine for *Star Trek: The Next Generation – A Final Unity* (Spectrum HoloByte, 1995), so the game runs on modern computers without DOSBox.**

OpenAFU is a new engine written from scratch that plays the original game's own data: its rooms, scripts, conversations, voices, music and films. It aims to behave exactly like the original. It contains **no game files**: you need your own copy of the game.

> **Work in progress.** OpenAFU is not ready for players yet. It doesn't find the game by itself yet, and parts of the game are still being checked against the original. For news, join the Discord (below).

## Trying it now (for testers and developers)

1. Build OpenAFU (see *Building from source* below), or use a build you were given.
2. OpenAFU reads the game's files from folders you list in `openafu.ini`, next to the program. Each folder goes on its own `data=` line. They must hold, between them:
   - the installed game folder (with `STTNG.OVL`),
   - the files on the game's CD,
   - the unpacked contents of the CD's `STTNG.ZIP`.

   ```
   data=D:\AFU\Install
   data=D:\AFU\CD
   data=D:\AFU\Unpacked
   ```
3. Start `openafu.exe` (on Linux: `openafu`).

Your original game files are never changed. Saved games go into the `save` folder next to the program.

## Keys

| Key | What it does |
|---|---|
| F11 | Borderless fullscreen on/off |
| F12 | Saves a snapshot of the game for bug reports (`save/f12-….sav`) |
| Esc | Pause menu (save, load, options, quit), as in the original |

All other keys and the mouse work as in the original game.

## Settings (`openafu.ini`)

| Line | Effect |
|---|---|
| `data=<folder>` | A folder with game files (see above; several lines allowed) |
| `movies=off` | No films |
| `startup=off` | Skip the logo and opening films |

## Community and reporting problems

Questions, ideas or a bug? **Join us on Discord: https://discord.gg/N8wuwK5hF**

When you report a problem, please bring `openafu.log` from the program's folder and, if you can, an F12 snapshot taken right when the problem is visible. Please don't share any of the game's own files.

## How it works (for the curious)

OpenAFU was built by studying the original program closely and rewriting it system by system: the away-team screens, the bridge, astrogation, engineering, conversations, films, sound and space combat. Each part is checked against the original game running in OpenAFU's own x86/DOS emulator, so that both show the same pictures and reach the same game state. Graphics, sound, mouse and keyboard go through SDL3.

The emulator is still in the source code as a developer tool, `openafu-emu`. It runs the original program (`STTNG.OVL`) itself and was used for OpenAFU's first test releases.

## Building from source

You need CMake 3.24 or newer and a C++20 compiler. SDL3 is downloaded automatically.

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

On Linux you also need the usual SDL3 development packages: X11/Wayland, ALSA/PulseAudio, and OpenGL (`libgl1-mesa-dev`). See `.github/workflows/build.yml`.

| Folder | Contents |
|---|---|
| `src/formats` | Loaders for the game's file formats |
| `src/game` | The engine: away-team screens, bridge, astrogation, engineering, scripts, conversations, space combat |
| `src/platform` | The programs: `openafu` (the game) and `openafu-emu` (the original program in the emulator, for developers) |
| `src/machine`, `src/dos` | The x86 interpreter and minimal DOS/DPMI environment used by `openafu-emu` and the tests |
| `tests` | Unit tests and test runners that compare OpenAFU with the original |
| `tools` | Scripts for checking OpenAFU against the original |
| `docs` | Notes on the game's formats and the engine |

## License

GPL-3.0-or-later. See `LICENSE`.

*Star Trek* and *Star Trek: The Next Generation* are trademarks of CBS Studios / Paramount. *A Final Unity* was published by Spectrum HoloByte. OpenAFU is a fan project. It is not affiliated with or endorsed by any of them, and it contains none of their files.
