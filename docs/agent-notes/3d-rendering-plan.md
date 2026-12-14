# Modern 3D rendering for astrogation and tactical — plan (2026-12-14)

Goal (the maintainer, 2026-12-14): modern 3D rendering as an engine enhancement for the 3D planets in astrogation, the galaxy / sector 3D maps (draggable with the mouse) and the ships in 3D combat.

## Where the engine stands today
- The native game (`src/platform/game.cpp`) draws every screen on the CPU at 640×480 and stretches that picture to the window with SDL's renderer (nearest-pixel scaling). Nothing in the native game is drawn by the graphics card yet.
- The graphics-card combat drawing from November (`src/platform/gl_view.*`, OpenGL 3.3, 4× MSAA; see 3d-acceleration.md) exists only in the developer build `openafu-emu`. It listens to the emulated original (`afu::dos::Scene3D` probes) and gets polygons that are already projected to the screen. The native combat (`src/game/space/render3d.cpp`, `pipeline.cpp`, `raster.cpp`) does not feed it.
- Astrogation is native and pixel-exact (`src/game/astro/*`): the maps are projected points, one-pixel lines and scaled pictures; the planet is a 256×168 generated surface map shown through a 120×120 sphere lookup table, turned in whole steps of the game clock.

## Rules for the whole plan
1. **Classic stays.** The CPU drawing that matches the original pixel for pixel remains in the engine, selectable, and is the automatic fallback when the graphics card or driver cannot do OpenGL 3.3. Enhanced drawing changes pictures only, never game logic, timing, hit tests' results or save files.
2. **One switch, plus single switches.** `graphics = classic | enhanced` in openafu.ini, and one setting per technique below so each can be turned off. The player sets them in the launcher (see "Launcher"), never by editing the file.
3. **Same source data.** Enhanced drawing uses the game's own models, textures, lighting values and planet recipe. No new art is needed for anything in stages 1–4.
4. **Measured, not eyeballed.** Each enhanced path has a test mode that draws at 640×480 with every enhancement off and is compared by program with the classic picture (as `afu-gl-test` did for combat).
5. The 2D parts of the screens (panels, buttons, text) stay the original 640×480 art, drawn over or around the 3D.

## Techniques to implement
### All three areas
| Technique | What the player sees | Notes |
|---|---|---|
| Drawing at the window's resolution | 3D is sharp at 1440p / 4K instead of 640×480 blown up | The largest single gain |
| Anti-aliasing: MSAA 4× (8× optional) | Smooth edges on hulls, planet rims, grid lines | Scene is tiny (about 1000 polygons), so cost is negligible |
| Sub-pixel positions | No wobble or "crawling" when things move slowly | Original snaps corners to whole pixels |
| 24-bit depth buffer | No flicker where surfaces are close together | |
| Smooth motion at the monitor's refresh rate, with VSync | Fluid turning of ships, maps and planets; no tearing | Combat's loop is already variable-step; maps and planet need in-between positions |
| True-colour drawing of the 3D | Smooth shading and transparency instead of 256-colour steps | 2D art keeps its palette |

### Ships and combat
| Technique | What the player sees | Notes |
|---|---|---|
| Perspective-correct texturing | Hull textures stop sliding and bending as ships turn | Original is affine |
| Texture smoothing (bilinear + trilinear) | No blocky texels up close | Needs textures converted from palette numbers to true colour first; switch for players who prefer the crisp look |
| Mipmaps | No shimmer or sparkle on distant ships | One texture per image (texture array), not the current shared atlas, so mip levels do not bleed |
| Anisotropic filtering 16× | Hull surfaces seen at a flat angle stay sharp | Free on any card from the last 15 years |
| Smooth lighting | No bands in the shading; light follows the hull smoothly | Same lights, ambient and light colour the original sets (AddDirectionLight, SetAmbient, SetLightColour); per-pixel if the models carry corner normals — to check in LoadModel |
| True-colour transparency | Shields, phasers, cloak and explosions blend smoothly | Replaces the palette blend table |
| Clean edges on cut-out textures | No jagged or dark fringes on see-through texture parts | Alpha-to-coverage with MSAA; mode 11 texel 0 |
| Distance haze in true colour | Same haze as the original, without banding | BuildHazeTable |
| Sharp stars | Star field drawn as fine anti-aliased points | `stars.cpp` |
| Every draw path at full resolution | Beams, torpedoes, target arrow, wireframe cube, sensor box all sharp | Paths 0xbceb8, 0xbdac4 and the cube were left at low resolution in November |
| Optional: glow (bloom) | Phasers, torpedoes, engines and explosions glow softly | Off by default; subtle |
| Optional: texture replacement folder | Lets the community supply high-resolution hull textures | A hook only; no art shipped |

### Galaxy and sector maps
| Technique | What the player sees | Notes |
|---|---|---|
| Maps as real 3D on the graphics card | Same layout and colours, sharp at any resolution | Same projection numbers (0x53df1) |
| Anti-aliased lines with proper thickness | Grid, stalks, selection box and course line smooth instead of stair-stepped | Thickness scales with resolution |
| Filtered star and unit pictures | Star pictures stay clean when scaled | Mipmaps for the small far ones |
| Depth fade | Far stars and grid lines slightly dimmer, so the 3D shape reads at a glance | Optional switch |
| Mouse drag to turn | Hold the left button on the chart and drag: the map turns with the hand | See below |
| Mouse wheel zoom | Closer / further | Optional; limits set from the original's distances (0x780 galaxy, 0xd2 sector) |
| Smooth turning | Arrow buttons turn fluidly instead of in 3° jumps | Same speed as the original |

### Planets
| Technique | What the player sees | Notes |
|---|---|---|
| Planet as a real textured sphere | Round, sharp planet at any resolution | Uses the same generated surface map, so every planet is the one the original shows |
| Smooth rim (anti-aliasing) | No stair-steps on the edge | |
| Filtered surface with mipmaps | Surface detail smooth, no sparkle | |
| Continuous spin | Rotation glides instead of ticking | Fraction of the game clock |
| Optional: sunlight side and shadow side | Day / night edge, darker rim | Light from the system's star |
| Optional: surface relief | Mountains and craters catch the light | The planet recipe already makes heights (0x588fb, craters) |
| Optional: atmosphere glow | Thin glowing rim on worlds with air | By planet class |
| Optional: finer surface | More detail from the same recipe at a larger map size | Only if the large shapes stay identical; to be tested per kind |

### Deliberately left out
- FXAA / TAA: they blur or smear; MSAA does the job here.
- Shadows, ambient occlusion, reflections, normal maps, physically based materials, motion blur, depth of field: they need new art or do not suit low-polygon ships in open space.
- Widescreen 3D view: a layout change, not a rendering technique; separate decision.

## Dragging the maps
- Left button down on the chart, moved more than 4 pixels: turn. Horizontal movement changes angle A (0x2102bc), vertical changes angle E (0x2102be). Released without moving: the original's click (selection, hit test 0x4f6f4) exactly as now.
- The angles become fractional in memory; the save block still stores whole degrees, so saves stay compatible with the original.
- E keeps the original's limits (to be read from the arrow handler 0x43cf0 before coding).
- The hit test uses the camera actually shown, so what is under the pointer is what gets selected.
- Arrow buttons, the centre reset and auto-turning keep working and use the same camera.
- Works in classic drawing too (the map is cheap to redraw), so dragging does not depend on the graphics card.

## Launcher (the maintainer, 2026-12-14)
- The launcher (`src/platform/source_picker.*`, today shown only on the first start or with Shift held; `game.cpp` line ~348) is shown on **every** start. With a working game copy already remembered it opens ready to go: ENGAGE starts the game at once, and Enter does the same.
- It gains a second page, **ENHANCEMENTS**, in the same panel style: the master switch Classic / Enhanced, then one toggle per technique grouped as in the tables above (General, Combat, Star maps, Planets), with a "Defaults" button. Anti-aliasing is a choice (off / 4× / 8×), the rest are on / off.
- Toggles for techniques that are not built yet are not shown; each appears with the stage that delivers it.
- When the graphics card cannot do OpenGL 3.3 the page says so and shows Classic as the only choice.
- Choices are written to openafu.ini with the other settings (the existing "keep the other settings" write at `game.cpp` ~368). The Shift check and the "Hold Shift while starting" hint (~521) go away.
- Test and sweep runs need a way past the launcher without a person: a setting or environment variable that skips it (developers only, not in the README).

## Stages
1. **Foundation.** The launcher on every start with its ENHANCEMENTS page (master switch only at first). The native game's window moves onto OpenGL 3.3 (reusing `gl_view`), with the 640×480 screen as one layer and a full-resolution 3D layer inside a rectangle of it. Settings and the classic fallback. The log says which drawing is in use. No visible change yet except identical output.
2. **Combat.** The native renderer hands its polygons to the graphics card before projection (positions in camera space, texture, light, mode) instead of the emulator probes. Then: full resolution, MSAA, perspective-correct textures, true-colour textures with mipmaps / trilinear / anisotropic, smooth lighting and transparency, haze, stars, remaining draw paths. The 2D panel is layered over the view properly (replaces the `hidden` mask guesswork).
3. **Maps.** Dragging first (works in classic), then the galaxy and sector maps on the graphics card with smooth lines, filtered pictures, depth fade, wheel zoom, smooth turning.
4. **Planets.** Sphere on the graphics card from the generated map, smooth rim, filtering, continuous spin; the same sphere for the viewer in orbit once that is native.
5. **Optional polish.** Glow, planet sunlight / relief / atmosphere, finer planet surface, texture replacement folder.

## To check in the original's code before coding — answered 2026-12-14
- **Corner normals: yes.** Each submesh record (0x2c bytes, model file) has +0x20 a corner normal table (3 floats per vertex, object space) and +0x24 a face normal table; +0x28 face planes, +0x10 texture coordinates. The emitter (emit.cpp, from 0xc8xxx) lights each corner with its own normal (`vertex_light`) unless the material has flag 0x200 (one light per face, `face_light`, the normal negated for back faces drawn with v == 2). The lights are turned into the object's frame first (`lights_for_object`). Light = ambient [0x237088] + Σ max(0, dot(light dir, normal)) over the lights at 0x236f64 (0x1c each, direction at +0x10), ×65536, at most 0x20000 (math3d `light_level`); the filler's shade row is (light + 0x800) >> 12. So per-pixel lighting can interpolate the object-space corner normal and apply the same formula per pixel.
- **Angle E has no limits** (0x43cf0 and 0x437d3 read in Study/build/fx/src/astro2.c): both A (0x2102bc) and E (0x2102be) wrap 0..359; arrows step ±3°; a second press within 0x3c ticks starts turning, 1° every 0x13 ticks from the angle at that moment; the centre button sets E 6 / A 3 or stops turning. Dragging therefore wraps E too.
- **Palette in combat:** the 3D library's tables (shade table 0x24e384, colour cube, blend, fade, haze 0x23c784) are built once per battle by `set_3d_palette` (setup.cpp, 0xc04b8 + builders). After that only the shown colours (the DAC) change: screen fades 0x23940 scale the whole DAC by level/17 (the palette buffer 0x20f6e8 is kept); a hit on some ships flashes colours 0 and 0xac for a frame (fx.cpp / space_loop.cpp); the sensor display rewrites colours 0xf5..0xff (scanner.cpp, 0x20f9c7); a panel picture loads the lower half 0..0x7f (viewport.cpp). Red alert changes panel buttons only. → Keep the texel → shade-table step as indices and apply the current DAC each frame (as gl_view does); true-colour (filtered) textures are made from the current DAC and rebuilt when the colours they use change.
- **Planet clouds can be their own layer.** 0x5a6e9 writes one map whose byte is g·8 + t: g = surface height >> 4 (16 shades), t = cloud map >> 5 (8 levels toward white), both with random dithering; the palette entry g·8+t is the shade colour of group g mixed toward white by t/7. Both parts come back exactly from the finished map (byte >> 3, byte & 7), so a sphere can draw surface and clouds as two layers and still give the original picture. In the original the clouds turn with the surface (one map, one turn).

## Stage 2 progress — combat on the graphics card (2026-12-14)
**How it works.** `afu::space::GpuCapture` (src/game/space/gpu_capture.*) records each frame while the classic drawing goes on unchanged, so logic, timing and the original's depth buffer stay exactly as before. It is active only when the display is enhanced (`CombatScreenIo::gpu`); otherwise every hook is a null-pointer test.
- Hooks: `begin_frame` (raster.cpp) → `view_begins` (projection 0x211e74/7c, centre 0x211ecc/c8, origin, clip bounds, depth scale 0x1024c4); the emitter before clipping (emit.cpp) → `corners` (lists A/B: view-space x y z, fog, light, u, v), `cancel` when clipped away; `draw_polygon` → `polygon` (texture recorded, or the one colour through the colour cube); `fill_spans` → `filler` (the filler the original chose: kind, depth, texture, shade, fog, see-through texel 0, translucent); `run_filler` → `pixel` (which screen pixels a filler wrote, and what was there first); flush 0x2769f → `finish` → `CombatServices::scene`.
- Layers per frame: **under** = the screen with the 3D's own pixels replaced by what was there before them; the **polygons**; **over** = pixels that changed since the 3D began and are not a filler's (panels, text) plus the pointer (`combat_screen.cpp` marks the pixels the pointer changed).
- Textures are keyed by address, size and 64 sampled pixels (the game reuses texture memory within a frame), and kept on the card by a hash of their pixels.
- GlView (`present_scene` / `capture_scene` / `draw_scene`): corners go to the card in clip space. The shader does the fillers' look-ups: texel at floor(u + 0.5) of the rounded corner values, light row and fog row rounded the same way, then the palette (the current DAC); texel 0 discarded for the see-through kinds; translucent polygons blended with alpha (64 − level) / 64. Depth: gl_FragDepth = 1/z in a 32-bit float buffer, GREATER (the original's strict "nearer wins"), cleared per view; polygons drawn without depth in the original are drawn without it here. Each view is scissored to its clip window. Rendered into an off-screen (multisampled) buffer, resolved, then copied into the window's 4:3 rectangle.
- Settings (openafu.ini, launcher ENHANCEMENTS page with an explanation on hover): `resolution=full|game`, `antialiasing=off|4|8`, `subpixel=on|off`, `perspective=on|off`.

**The check** (`AFU_GLCHECK=1`): each combat frame with 3D is also drawn at 640×480 with every enhancement off (corners snapped as the original rounds them, `trunc(x·kx/z + 0.5 + cx)`; depth the original's whole `trunc(scale/z)`; interpolation across the screen; no anti-aliasing) and compared with the classic picture. `AFU_GLCHECKDUMP=prefix` (+ `AFU_GLCHECKAT=n,...`) saves classic / gpu / diff / enhanced pictures, the polygon list, the textures and the raw tables of those frames.
- Measured offset: the card's pixels match the original's spans best with the polygons moved (0.49, 0.49) game pixels (grid search over the slot-0 battle: 0.5,0.5 → 667 differing pixels per frame, 0.49,0.49 → 582, 0,0 → 991). `AFU_GLOFF=dx,dy` overrides it for tests.
- Result (slot-0 battle, 100 frames): about 1240 3D pixels per frame, 556 differ, 227 of them noticeably (colour found nowhere among the other picture's 3×3 neighbours). What remains: one-pixel differences along edges (the original's span rule is not the card's) and, almost all of the noticeable ones, far ships whose textures are squeezed 5–6 texels into a pixel, where a half-pixel difference picks other texels. Example: the Garidian shield (kind 11, mostly see-through texture of thin lines) looks like a solid blue globe in the original because its sparse sampling happens to hit the lines; at full resolution more of the gaps show. Texture filtering (next) is the proper cure.
- Classic stays identical: regress g3d-s2 against g3d-base / g3d-base2: all 42 pictures 0 pixels differ.

**Next in stage 2:** true-colour textures with mipmaps, trilinear and anisotropic filtering (cut-out textures through alpha-to-coverage); smooth lighting and haze derived from the shade and fog tables; stars; the remaining draw paths (0xbceb8 lines, 0xbdac4, the tactical cube).

### Stage 2, second part: full colour (2026-12-14)

- **Checked in the original first:** how the light and haze tables are made (setup.cpp `build_shade_table`, `build_haze_table`). Light row k (0..32) is the colour × k/16, each channel capped at the light colour (0x237098/94/90); haze row k (0..16) moves the colour toward the haze colour (palette index 0x260490) by k/16; both then rounded to the nearest of the 256 colours. Fitted against the captured tables: the error is 3–8 per channel, the rounding itself.
- **Drawing:** with `truecolour=on` the shader works those formulas on the palette colours directly; textures become RGBA8 textures with mipmaps (made per texture contents, colours and texel-0 handling, kept by hash, dropped after 30 frames unused once over 256), see-through texels get the average colour of their solid neighbours (4 rounds) so smoothing brings no dark fringe. Options: `smoothtextures` (bilinear + trilinear mipmaps, and texel / row positions no longer rounded at the corners), `anisotropic` (up to 16×, if the driver has it), `smoothlighting` (light and haze rows not rounded), `cleancutouts` (alpha to coverage for see-through texels when multisampled and not blended).
- **Check:** `AFU_GLCHECK` also draws each frame in full colour with no smoothing and compares it with the graphics card's own 256-colour picture of the same shapes: a pixel more than 40 per channel away (the tables' largest rounding step) is counted. Result over 400 battle frames, explosion included: 0. (Compared with classic instead, ~16 pixels per frame stand out; all are texel-edge pixels where the 256-colour graphics-card picture already differs, found with emul.py.)
- Translucency in full colour mixes the true colours by the polygon's level (the tables' rule) and so does not reproduce the original's signed-index quirk.

### Stage 2: stars (2026-12-14)

- **Checked in the original first:** each frame `space_frame` clears the view (0x14a94), draws the stars (`update_stars` → `move_stars`, stars.cpp: 0x5dc stars, float positions, whole pixel = trunc(x) (× scale) + centre, drawn by `draw_star` in 7 patterns through `put_pixel`), then the 3D. So the stars are in the layer under the 3D.
- **Capture:** `move_stars` tells the capture where each star is exactly (`star_begins`, `star_ends`); `put_pixel` reports the star's pixels (colour, what was there). They are kept across `start_frame` (which comes later, at the 3D's first view) and dropped on frames without 3D.
- **Drawing:** a star pixel still in the under layer with its last star's colour shows the first colour before it there instead; the card then draws each star pixel at its star's exact position as a round dot (half-size 0.75 game pixels, solid to 0.45, fading to the edge: about the light of one pixel), before the 3D. With `subpixel=off` (snap), whole-pixel squares.
- **Check:** `AFU_GLCHECK` draws stars too, as squares on whole pixels, so the classic comparison covers them; the counts stayed as before.
- **The remaining draw paths** named in November (0xbceb8 two-pass polygons, 0xbdac4 lit face colour) are already captured by the native hooks (raster.cpp `draw_polygon` both kinds; emit.cpp the lit colour); beams and torpedoes are 3D polygons and so drawn by the card. Checked with a dump: in the battle view (origin 319,23, 320 × 220) no pixel is left in the over layer; the over pixels are all on the panels.
- **Still 2D, on purpose:** the far target's 5 × 5 box (flight.cpp, `vline`/`hline` at whole pixels on top of the 3D) and the edge arrow (sensors.cpp `target_arrow`, a sprite), and the sensor display on the left panel (the "cube": sensors.cpp `sensor_grid`, horizontal and vertical lines on whole pixels, a perspective floor, three fixed slanted lines, ship marks and trails). Enlarged by whole pixels they are already as sharp as their design. Candidate for stage 5: the sensor grid gliding between pixels as it scrolls (its scroll is kept in floats, 0x211280) and the three slanted lines anti-aliased.

### Stage 2: per-pixel light (2026-12-14)

- **Checked in the original first (the plan's "to check in LoadModel"):** the models do carry corner normals (0x2369cc, one per vertex, 0xc bytes) besides the face normals (0x2369d4). emit.cpp works a corner's light out as `light_level` (math3d.cpp 0xbdbd0): ambient (0x237088) + the sum of the positive dot products with the light directions (count 0x23707c, 0x1c-byte lights at 0x236f64, direction at +0x10), at most 2, as 16.16 (0x10000 with no lights). Gouraud kinds use the vertex normal, the "face" ones (flags 0x200) the face normal (negated for a back face drawn anyway, v == 2).
- **Capture:** emit.cpp tells the capture each corner's normal (`corner_normal`, by its place in list A); `corners` attaches them and the current lights (kept once per set, `CapturedFrame::lights`, the polygon's `lights`).
- **Drawing:** with full colour and smooth lighting, a shaded polygon whose corners all have normals gets the light for each pixel from the interpolated, normalised normal with the same formula (16 rows to 1); runs keep one light set, sent as uniforms.
- **Check:** `AFU_GLCHECK` works every captured corner's light out again from its normal and lights: in a 200-frame battle 0 of 419,187 corners differ from the original's value.
- Classic regression note: the f12-397 picture is timing-dependent (25 pixels differ in some runs, with this build and the one before alike; 0 on a rerun).

## Stage 3 progress — the maps

### Dragging (2026-12-14)
- `Astro::drag` (astro.h): a press on the chart (10..0x17f × 0x13..0x16e) no longer clicks at once; `astro_hold` (each tick while held, game.cpp) turns the view once the pointer has moved more than 4 pixels: A = A₀ − 0.5·dx, E = E₀ + 0.5·dy degrees (the side nearest the viewer follows the hand: at A = E = 0 a point's screen x changes by vz·dA and its y by −vz·dE, near points having vz < 0), both wrapped 0..360 (the original has no limits on E); it stops the automatic turning as the centre button does. `astro_release` (game.cpp `release`) applies the last position, and without dragging makes the original's click (0x443fd) at the press position. Scripted clicks press and release at once, so they click as before.
- Fractions of a degree: `frac_a` / `frac_b` beside the whole `angle_a` / `angle_b`; `Projection::set` takes doubles, trunc(deg · 16384 / 360), which for whole degrees is the original's (deg << 14) / 360. The arrows and the automatic turning clear the fractions (they step from whole degrees, as the original); the readouts and the save block keep whole degrees.
- Checks: classic regression 42 of 42 identical; star map pictures old build against new at A = 6, 45, 90, 200, 333 identical; a plain click on the chart (selecting another sector, course line) identical old against new; a scripted drag (press 200,190, move to 230,180, release 290,160) gives E 348 / A 321 as computed. Test tool: scratchpad `tools/astro.sh` (slot-0 save, the bridge's astrogation hotspot 262,229 at 4 s).

### The charts on the graphics card (2026-12-14)
- **Recording** (`astro.cpp`, `ChartScene` in astro.h): while `Astro::enhance.record` is set (game.cpp: enhanced drawing with `starmaps=on`), `draw_panel` keeps everything the galaxy and sector views draw, in order: lines (`line()`: both the original's whole-pixel ends and `Projection::exact` ends, with depths), dots (one pixel / plus of five / ring of eight), pictures (`blit_centred` and the sector's scaled `blit_scaled`, top left and size both as drawn and exactly), and texts as their changed pixels (`text()` compares the area before and after). The system view is not kept (its planet picture comes in stage 4). `Projection::exact` gives sx + p + 0.5 (pixel-centre terms): the original chops p towards zero, so its pixel is always within a pixel of the exact place and the picture stays continuous across the centre.
- **Replay check, every frame:** the kept items are drawn again with the original's own drawing functions onto the screen as it was before the panel (`replay_chart`); every chart-window pixel that differs from the classic chart goes into `ChartScene::leftover` and is shown as it is. Result in all runs: 0 pixels left over (galaxy and sector, turning, zoomed), so nothing the chart draws is lost.
- **Drawing** (`GlView::draw_chart`): the classic screen, then the chart window (10..0x183 × 0x13..0x155) cleared to colour 0x80 and the items in their order: lines as quads 0.8 game pixel thick with round ends and a one-window-pixel soft edge; dots as round points (one pixel: radius half a game pixel, plus: 1.3, ring: radius 1.0 width 0.9); pictures as quads from palette-index textures (index 13 see-through, edges filled from neighbours, mipmaps, bilinear/trilinear) at their exact places; texts' pixels as squares; then the leftover pixels and `over` (game.cpp: chart-window pixels changed after the chart: the panel's edge picture 69, the pointer) from the classic picture. Depth fade mixes towards the background by 0.6 × (depth + R) / 2R, R = 80·32·√3 (galaxy) or 10·32·√3 (sector). MSAA as chosen.
- **Card check** (`Display::check_chart`, AFU_GLCHECK): the same drawing with `snap` (whole pixels: lines one pixel across their minor axis to half a pixel past the end pixels, squares for dots, pictures unsmoothed at their drawn places) at 640 × 480 against the classic picture. Galaxy: 16 of ~8200 chart pixels differ per chart, 0 noticeably (line rounding). Sector: ~370 of ~5900 differ, ~25 noticeably: the shrunken pictures (0x32c44 steps through source pixels with its own counter; the card samples the nearest).
- **Wheel zoom** (game.cpp `wheel`, AFU_CLICK test code 6000 + n, y − 100 notches): `enhance.zoom[galaxy / sector]` × 0.88 per notch, 0.3 .. 2.0, snapping back to 1 near it; the viewing distance (0x780 / 0xd2) times it (`zoomed`). It moves the chart's positions themselves, so a click picks what is shown. Reset to 1 when the setting or star maps are off.
- **Smooth turning** (`shown_angles`): while turning, the part of a degree the 1°-per-0x13-ticks turning has gone since its last whole step; an arrow's single 3° step glides in over 12 ticks (`step_da/db`, `step_clock`). Only the projection uses it; `angle_a/b`, the readouts and the save block stay as the original's.
- Settings and launcher: `starmaps`, `smoothlines`, `filteredpictures`, `depthfade` (off by default), `wheelzoom`, `smoothturning`; STAR MAPS group (the last five dimmed without DRAWN BY CARD). The launcher now shows the pointed-at setting's explanation in the introduction's place (three lines), with a short hint beside EXIT / ENGAGE.
- Checks: classic regression 42 of 42 identical; game pictures with star maps on and no wheel byte-identical with the previous build (sector view, clicks, at 5 / 8 / 10.5 s); combinations smoothlines=off, filteredpictures=off, starmaps=off, smoothturning=off + wheelzoom=off + depthfade=on, antialiasing=off + resolution=game all ran with the replay at 0 left over; combat checks unchanged (full colour 0 beyond rounding, per-pixel light 0 corners wrong); enhanced 2D sweep 14,997 pictures, 0 differ; unit tests pass.

## Stage 4 progress — the planet (2026-12-14)
- Where planets are drawn natively today: only astrogation's system view (`draw_system`, the 120 × 120 picture at 0x8c, 0xb0 from `PlanetPicture`, fractal.cpp). The bridge viewer in orbit is not native yet, so the sphere is not used there; it can be once it is (same `PlanetScene`).
- **Recording** (`PlanetScene` in astro.h, set at the end of `draw_system` when `enhance.planet`): the picture (its 256 × 168 surface map and its image), the whole-column turn the original used (`clock >> 4`), the same exactly (`clock / 16`, mod 256; with `turn_override` or smooth spin off the whole turn), and the screen as the planet left it (`drawn`; game.cpp shows the window's pixels changed after it, the pointer, over the sphere).
- **Drawing** (`GlView::draw_planet`, `kPlanetFs`): the classic screen, the 120 × 120 window cleared to 0x80 (what the original keeps round the disc), then a quad on which each point works out the original's lookup (0x5a9ea): x, y from the disc's middle in game pixels, z = √(3600 − x² − y²), column (atan(x / z) + 90°) · 256 / 360 + turn, row (atan(y / √(z² + x²)) + 90°) · 168 / 180. Snap (the check): at pixel centres, whole column, the upper half's rows as worked out and the lower half's mirrored (168 − int(168 − v)), `texelFetch`. Smooth: the map as a true-colour texture (the shown colours, so the planet's palette entries 1..0x7f and fades apply) wrapped round, bilinear / trilinear / anisotropic, the rim's alpha from the distance to the edge in window pixels (anti-aliased at any resolution), the turn between columns.
- The original does not draw colour 13 (0x32b99) and keeps what an earlier turn left there (trails); the sphere draws the planet's own colour, and the check leaves those pixels out.
- **Check** (`Display::check_planet`, AFU_GLCHECK): the snap sphere at 640 × 480 against the classic picture on every disc pixel. Two planets, all setting combinations (smoothsurface=off, smoothspin=off, antialiasing=off + resolution=game), ~250–320 pictures each: **0 of ~3 million disc pixels differ**; game pictures byte-identical with the previous build (system view, planet picked, at 9.5 / 10 / 11 / 12 s); planets=off falls back to the classic path (glcheck 0 differ).
- Settings: `planets`, `smoothsurface`, `smoothspin`; launcher group PLANETS. The launcher's page moved up (two-line introduction, which shows the pointed-at setting's explanation; DRAWING buttons 278..330; groups from 342) so that four groups fit above EXIT / ENGAGE.
- Also: classic regression 42 of 42 identical (slot 7 showed 6 pixels once while the 2D sweep ran at the same time; 0 in four reruns with this and the previous build: timing); enhanced 2D sweep 14,917 pictures, 0 differ; unit tests 6 of 6.
- Not done here (stage 5, optional): sunlight side, relief, atmosphere glow, finer surface, clouds as their own layer (byte >> 3 / byte & 7, see above).

## Stage 5 progress — optional polish (2026-12-14)
All off by default, each with its own setting and launcher switch; none is used by the checks (`check_scene` and `check_planet` build their own options, so they stay exact against the classic picture), and none touches the game's own screen, logic or timing.
- **Glow** (`glow`, SPACE COMBAT): after the 3D (`draw_scene`), before the game's panels: the picture so far blitted to a quarter-size texture, a two-pass Gaussian blur whose first pass keeps only the bright part (smoothstep 0.75..1.0 of the brightest channel), added (ONE, ONE) at 0.75 inside the 3D views' rectangles only. Seen: the hull, phasers and the planet's lights glow, the panels and text stay sharp.
- **New textures** (`newtextures`, full colour only): `GlView::replaced_texture`, before `texture_for`: `<exe>/textures/<CapturedTexture::hash as 16 hex>.bmp`, any size (the shader samples true-colour textures at (texel + 0.5) / the original's size, so any size lines up); see-through from the picture's own alpha or else the game texture's colour 0 (cut-outs); brightness scaled by the game texture's current average brightness over the first one seen, so fades and dimming follow. `<exe>/textures/originals/` present: each texture seen is saved there (true colour, as shown when first seen). Tried: all 70 hull textures of the slot-0 battle saved, recoloured at 4 × size and loaded back: both ships drawn with them; the checks unchanged.
- **Planet sunlight / relief / atmosphere** (`planetlight`, `planetrelief`, `planetair`, PLANETS; smooth drawing only): light from the chart's left (the star's side in the system view), day/night by smoothstep of N·L, ambient 0.1; relief: the map's brightness differences across one texel as a height slope tilting the normal along east / south; atmosphere (classes H, J–N, S, T, `PlanetScene::air` from the class) a rim 4 game pixels past the disc in the planet's own average colour (the map's last mip level) mixed toward sky blue, lit by the same light, and the air thickening towards the limb; coverage of disc and air combined so no dark seam. The planet check still 0 differ with them on (it draws the snap sphere).
- Checks with the final build: classic regression 42 of 42 identical (f12-214 showed 16 pixels once while a build ran beside it; 0 in four reruns with this and the stage 4 build), enhanced 2D sweep 15,733 pictures 0 differ, unit tests 6 of 6, battle check as before (full colour 0, per-pixel light 0), planet check 0 differ with all three planet extras on.
- Not done: a finer surface (would need the generator run at a higher size, which is not the original's surface any more: left out), bloom on the star maps (not needed).

## Defaults, sections and the F1 menu (2026-12-14)
- Every technique is on by default, the stage-5 extras and depth fade included. openafu.ini keeps `graphics=`, `settings=2` and only the switches that differ from the defaults (`GraphicsSettings::lines`); a file without `settings=2` (0.1.2 and older wrote every switch) has its formerly-off-by-default switches put back to the default (`after_reading`). The launcher's DEFAULTS restores the defaults and keeps classic/enhanced.
- The launcher's look (colours, Painter, Font) and the switch list moved to `src/platform/lcars.*`. Each switch has a `section` (GRAPHICS today); the launcher shows one tab per section under ENHANCEMENTS and combat's F1 menu one page per section, so enhancements that are not about drawing (dialogue boxes, inventory, ...) get sections of their own. Only GRAPHICS' switches are dimmed with classic drawing. Button text is centred with `lcars::middle`.
- Enhanced F1 in combat: `src/platform/options_menu.*`, drawn with SDL's software renderer into a 1280 x 960 picture that GlView lays over every picture (`set_overlay`, `draw_overlay`, see-through around the panel). Drawing switches take effect at once (`Display::set_settings`) and are saved with `remember_graphics()` in game.cpp.
