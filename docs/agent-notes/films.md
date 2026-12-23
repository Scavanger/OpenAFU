# Films (FVF) — native decoder and player, 2026-12-06 (commit 70a482b, local)

## Format and decoder (src/formats/fvf.cpp, include/afu/fvf.h)
- 320x200, 66666 µs a frame (15 a second); sound 8-bit unsigned 22050 Hz mono, one piece per frame. Header and frame layout as in fuzzie's ScummVM "unity" engine decoder (LGPL 2.1), which the port follows.
- Picture = a full-size "video" plane (green) and two half-size colour planes (red, blue), rebuilt each frame from 4x4 / 8x8 blocks of the previous picture (brightness change, mirror, turn), moved blocks, raw blocks and "unchanged" runs. Key frames (flag 1) are decoded 16 times.
- Buffer order: the new picture is written into the current front planes, reading the back ones, then they swap (flags 1 or 4). Getting this wrong showed every other frame twice and smeared colour.
- Output pixel: R = colour plane 1, G = video plane, B = colour plane 2. The original's 15-bit modes show each >> 3; native keeps all 8 bits (the original's 24-bit modes LO24/HI24 show it that way).
- Checked: harness (Video=LO15, 320x200 screens) frames 18–29, every captured frame up to 404 of TEASER.FVF are pixel-exact after the 5-bit cut. Golden test: afu-golden-tests with AFU_FILMS_DIR (frames 18, 20, 22, 104, 254, 404).

## Original playback (lib/movie.cpp 0x1a1c6)
- Marks the movie.map entry seen (0x19f1d), master volume full (0x237a0), returns if Movies=OFF (0x18955b) or Esc is already waiting. Stops the sound bed (0x22ce4(0)), sets the video mode from sttng.ini Video= (LO/HI × 8/15/16/24; HI with Scale doubles to 640x400 at y 40, else a 320x200 box centred), plays until the end or Esc (GetKeyAscii 0x1b), restores the screen and restarts the bed (0x22ce4(1)).
- Decoder library at 0xb4cf0 (frame decode 0xe5740, screen output 0xe4130 with per-mode block routines in a run-time table at 0x171310).
- Startup films: 0x13c2e plays teaser.fvf, title.fvf, marks shiptour.fvf. Away screens: general result +0x14 → 0x19ec1(id) → movie.map (ids 51 finale1, 53 chodprop, 6 chodesc …).
- Sound bed: the pause menu also stops it on opening and restarts it on closing (0x1200d) — now done natively too.

## Native player (src/platform/film_player.cpp)
- Blocking, like the original. The 320x200 picture fills the 640x480 screen (as on the original's monitor), nearest-pixel scaling; sound on its own stream at the voices/effects level; Esc skips; F11 full screen; closing the window ends the program.
- The game clock moves on by the film's length afterwards (the timer kept counting in the original).
- openafu.ini: `play_film=<file>` (several allowed) plays films before the away screen — used now to watch the opening films; `movies=off` turns films off.
- Tests: AFU_FILM=<file>, AFU_FILMID=<movie.map id>, AFU_FILMSKIP=<ms>, AFU_FILMSHOTS=<prefix>.

## Video packs (2026-12-23)
- Format: `docs/formats/video-packs.md`. Finding, choosing and installing packs: `src/enhance/video_pack.cpp`. Matroska reader: `src/enhance/mkv_reader.cpp`. ZIP files: `src/enhance/zip_reader.cpp`. Decoder thread (dav1d): `src/platform/hd_film.cpp`.
- `play_film` decodes the FVF as always (sound, length, Esc). With `FilmOptions::hd` it shows the pack's picture for the elapsed time instead. The picture never waits for the decoder; if the pack fails, the film goes on with its own pictures.
- Pack pictures reach `GlView::present` with `detailed`: linear filter, no Lanczos or xBR. The CRT screen still applies.
- dav1d has only Meson files, so `cmake/dav1d/CMakeLists.txt` builds it. When changing `DAV1D_RELEASE`, compare its source lists with dav1d's `src/meson.build`, and `config.h` with `meson.build`. nasm is optional.
- Speed, 1280x800 10 bits, plain C, on the development machine: 125 to 159 pictures a second (30 are needed). Decoding alone takes about 30 ms of processor time a picture in plain C and 4 ms with nasm's assembly; the conversion to RGB comes on top.
- Tests: `video_pack`, `hd_film`. In the game: AFU_FILM, AFU_FILMSHOTS. In the launcher: AFU_PICKERVIDEOS=<folder or .zip> (as picked for INSTALL VIDEO PACK).

## Not done (as of 2026-12-06)
- The opening sequence itself (teaser → title → bridge) needs the native game start; the player is ready for it.
- Seen-film marks (for the computer's film list) are not kept.
