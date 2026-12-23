# Video packs (OpenAFU's own format)

New pictures for the game's films. A pack is a folder in `Enhancements/Videos` beside the program. Its folder name is what `hdvideos=` in `openafu.ini` holds (not `off`, not starting with a dot). Never commit a pack or part of one: it is made from the game's films. The clip in `tests/data/video_pack` is made up (plain colours).

## Files

`pack.toml` (optional) names the pack in the launcher. Without it the folder's name is shown.

```toml
[video_pack]
name = "Lanczos (Retro)"
```

Each film has a video and a `.toml` of any name, usually `<CRC>_<film>.toml`:

```toml
[pack]
version = 1
name = "teaser"
source_crc = "0ED80177"       # CRC-32 of the whole .FVF file
source_frames = 1700          # the frame count in its header
frames_per_source_frame = 2   # 1 to 8 pictures for each film frame
width = 1280
height = 800
video = "0ED80177_teaser.mkv" # a plain file name in the same folder
```

Other keys are ignored. The reader knows sections, texts and whole numbers, not all of TOML. A film is replaced only if both CRC and frame count match. The FVF files of the English CD fit the packs made so far.

## As a ZIP file

The launcher also installs packs from a ZIP file: with the files at its top (the pack's folder is then named after the ZIP file) or in one or more folders (each keeps its name). Stored and deflated files, also ZIP64, but not encrypted ones. Only packs in folders are played, so a ZIP file left in `Enhancements/Videos` does nothing.

## Video

- Matroska with one AV1 track, no lacing, compression or encryption. Sound tracks are ignored.
- 4:2:0 with 8, 10 or 12 bits, BT.709 or BT.601 (else taken as BT.709), limited or full range.
- Pictures of exactly `width` x `height`. They fill the 4:3 screen, as the film's 320 x 200 do.
- Picture `frames_per_source_frame * N` belongs to film frame N (from 0). At least `source_frames * frames_per_source_frame` pictures.

## Checking a pack

`afu-hd-film-tests <film.fvf> <pack folder>` prints how fast it decodes and how far its pictures are from the film's when shown up to four pictures early or late. The difference must be smallest at +0.
