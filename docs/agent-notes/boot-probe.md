# Headless boot probe (2026-11-28)

Goal: run the original game headless in Unicorn from main (0x13c99) to capture real states as test inputs.
Script: `Study\build\lift\boot_probe.py START LIMIT NPRINT` (function entries via block hook, runtime functions >= 0xb0000 auto-stubbed to return 0; memcpy/strlen/strcpy/memset real).

What happened, in order:
1. main calls 0x12517 (config reader) -> needs `sttng.ini` (written by SETUP/UVCONFIG; not in Extracted). 0x12ad7 is the config WRITER (keys: Audio, Port, Video, Sound, Music, Voices, Movies, Advice, VolMusic, VolSound, Dialogs, Scale, DPixel, Path, UniVESA). Stubbed 0x12517 to continue.
2. Next: 0x30701 formats `%ssttng.zip` and calls the C runtime (0xb1595, fopen-like) -> the game reads its files through its own zip/dir layer (lib/dounzip.cpp), which needs host file I/O stand-ins and then crashes at 0x36c5e (unmapped read) because the runtime stubs return 0.
3. Further layers not yet reached: VESA/UniVBE driver init, timer, mouse, sound/music drivers, FVF video, DOS extender runtime.

Conclusion: a full headless boot needs about six host stand-in layers (config, file/zip I/O, VESA, timer, mouse, audio, runtime). Each is small but the total is several sessions with an unknown number of surprises. Not attempted further. Cheaper alternative: build fixtures per subsystem from the real files (as the conversation/script ports did) and share them across functions. (Later done in the C++ engine, see m3-engine-status.md.)
