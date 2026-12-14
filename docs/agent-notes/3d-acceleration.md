# Combat 3D on the graphics card: findings and status (updated 2026-11-30)

Goal (the maintainer, 2026-11-30): the public release ships only once combat is drawn by the graphics card. The maintainer rejected the first, CPU-drawn high-resolution layer as "not 3D accelerated".

## Status
- **2026-12-14: removed from openafu-emu.** Rule (the maintainer): the emulator build stays purely original going forward. emu_main.cpp now draws only the original picture with SDL's renderer; no GlView, no Scene3D, no `hires3d=`. Scene3D and afu-gl-test remain as developer tools. The graphics-card drawing lives in the native engine (3d-rendering-plan.md).
- The window now draws with **OpenGL 3.3** (`src/platform/gl_view.{h,cpp}`, commit after 0e43483). It is delivered to OpenAFU-test and waiting for the maintainer to test.
- The game's screen is a texture. The combat 3D is real GPU triangles with a depth buffer and 4× MSAA.
- The shader does the original fillers' lookups:
  - textures as palette indices in a 2048² R8UI atlas;
  - the game's shade table and palette;
  - mode 11 texel 0 discarded;
  - translucency as alpha = (64 − shade/256)/64 (RGB blend instead of the palette-table blend).
- `hidden` mask (640×480): screen pixels drawn over the 3D afterwards, or changed since, discard 3D fragments.
- If OpenGL 3.3 fails, it falls back to the SDL renderer with the CPU layer. The log line `drawing:` says which one is in use. `AFU_NO_GL=1` forces the fallback.
- Pipeline: Scene3D capture → `build_gpu()` → `GpuFrame` → `GlView::present`.
- Verified offscreen: `afu-gl-test` under xvfb/llvmpipe on the combat frame matches the CPU drawing. 3037 pixels differ at 3×, 15 of them noticeably.
- Normal quit: an exit-code-0 stop reason with "Game message: Program terminated." no longer shows an error box.
- (This work is for the emulator build, openafu-emu.exe. The native combat in openafu draws on the CPU path of the native engine; see combat-port-plan.md, point 4 of the method.)

Test states on the device: `/tmp/eng/combat.state` (the maintainer's F12 snapshot: two ships) and `/tmp/eng/tac54.state` (combat through to an explosion).

## How the capture works
- **Capture.** A probe at 0xbcd70 (draw polygon, cdecl: vertices, material, flags, count, shade) records each polygon.
  - It records modes 5, 7 and 11, opaque and translucent.
  - Material: +0xc width, +0x10 height, +0x14 pixels.
  - Sub-pixel corners come from the probe at 0xc88f7 inside projection 0xc87b8:
    - fx = xc·[0x211e74]/zc + [0x1024cc] + [0x211ecc]; fy is the same with [0x211e7c] and [0x211ec8].
    - Matched to the polygon's vertex by (x, y, z).
  - A frame ends at ScreenFlush 0x343ee.
- **Replace.** The original skips drawing (bump 0x2369b8, `eip = pop`). Scene3D fills the game's depth buffer instead, so beams, sparks and shields are still hidden behind hulls.
  - Depth buffer: dword per view pixel from [0x236f0c], row pitch [0x211ed4].
  - Row-cleared flag bytes start at 0x236a14 and are reset per view (0xbcd34). On first touch, clear [0x211eec] dwords.
  - Stored value = vertex z × 2048.
- **Overlay.** The back buffer is snapshotted when each view's 3D begins and again at the flush. Pixels that changed in between, inside that view's polygon area, stay in front.
- **Staleness.** The 3D shows only where the current VGA screen equals the frame-at-flush. `active()` turns off after 8 polygon-free flushes; every combat flush seen so far had polygons.
- **Full-detail layout only:** [0x211f14] must be 640 and [0x211ed8] must be 0.

## Filler facts (span fillers chosen in 0xbde24)
- **Filler tables.** By default fillers come from 0x188aec, indexed mode*4 + gradient bits. With flag 0x20, set by bcd70 when shade > 0xff, they come from 0x188a2c instead.
- **Mode 5:** shadeRow[texel]. Shade table 0x24e384, row (light+0x800)>>12, 33 rows.
- **Mode 7:** 0x23db84[material & 0x7fff], then shaded.
- **Mode 11** (0xd3c10): raw texel, no light. Texel 0 is see-through and writes no depth.
- **Translucent** (0xd14e8 for mode 11, 0xd2134 for mode 5):
  - out = 0x23db84[ u16(f04 + 2·int8(dst)) + u16(f08 + 2·src) ].
  - f04 = 0x245f84 + a·0x200 and f08 = 0x245f84 + (64−a)·0x200, with a = shade>>8.
  - These fillers test and write depth. Shade 0x4000 draws nothing.
- **Typical combat frame:** mode 5 ≈ 600–800, mode 7 ≈ 20–120, mode 11 ≈ 6–18, mode 11 translucent ≈ 22–44.

## Performance
- Skipping the original rasterizer gives only about 8% more frames per game time. The game's own transforms and logic dominate, so a GPU draw alone is not a big framerate fix.

## Open
- Other draw paths (0xbceb8, 0xbdac4, the wireframe cube) are still the original's, at low resolution.
- No test yet on the maintainer's PC: the FULL view, multi-ship battles, leaving combat.
- Possible next steps:
  - texture smoothing (filtering in RGB);
  - perspective-correct texturing — the original is affine.

## Tools
- dos_run `AFU_R3D=scale[:replace]` with event `ms:g` writes:
  - `.orig`, `.r1` (1× replay plus a diff count), `.rN`, `.cN` (CPU window composite);
  - `.gpu` and `.screen`, the input for `afu-gl-test <stem> <scale> out.ppm`. Run it in the container with `xvfb-run`; Mesa and the GL dev headers are installed there.
- `AFU_ZDUMP` prints the depth scale. `AFU_FLUSHLOG` prints polygon kinds per flush. `AFU_POLYS` prints polygons with material words.
- Device build: `/tmp/eng/mk.sh N` builds `engine_src_vN.tgz` into `/tmp/eng/afu-run-N`.
