# Changes

## Unreleased

- Tactical now opens with the German CD release (issue #7). An unrecognized game program now returns to the bridge with a message instead of crashing during combat cleanup.
- Bug reports now include the Git commit and GitHub Actions build number in `openafu.log`. Away missions also log crew positions, floor regions and health.
- On Frigis, changing the floor pattern now checks where each crew member is standing after a room change or reload. Crew on the main platform stay safe.
- Beaming up restores the crew to full health for the next away mission. Saving and loading also preserves recovery from a stun.

## 0.3.0-alpha

### Widescreen and controls

- The bridge, viewscreen, transporter room and ship stations now have layouts for 16:9 and ultrawide displays. The transporter room lets you swap crew between pads and move equipment between the ship and the away kit.
- Away missions use the full window height. Pick a crew member on the left and manage inventory on the right. Drag an item to an empty slot to move it or onto another item to use it.
- Move dialogue boxes into the side areas. Expanded Choices fits more replies on screen, supports scrolling and lets you press **1–9** or **0** for the first ten replies. It also works in 4:3.
- The launcher and game remember their window sizes and fullscreen settings separately. **F11** toggles borderless fullscreen. Launcher animation and sound have independent switches.

### Graphics and saves

- Enhanced mode draws scaled characters and objects from their full sprite artwork, reducing shimmer as they move into the distance.
- Standard transports now use staggered filaments, a silver shimmer and a gradual fade. Turn off **Enhancements → Display → TNG Transporter** to restore the original dissolve. Classic mode and Chodak transports keep their original effects.
- Enhanced mode adds named saves beyond the original nine slots. Companion `.afu` files remember the selected crew member, inventory arrangement and dialogue positions without changing the original save format.

### Fixes

- Fixed a brief return to the 4:3 layout during course changes and beam-down transitions.
- Kept console messages aligned with the room artwork on widescreen displays, including the warning on Cymkoe IV.
- Shortened the descent for low objects such as the cable on Cymkoe IV, keeping the strands at the same speed and spacing as crew transports.
- Restored the correct character pose after certain conversations, including Aelont's after leaving stasis.

## 0.2.3-alpha

- The face in the speech box talks: while a line is spoken, the speaker's head next to the text moves its mouth, and rests when the voice ends, as in the original. It used to show one still picture for the whole line. (The portrait in the away-team panel does not talk, in the original either.)

## 0.2.2-alpha

- Astrogation, Enhanced drawing: zoomed in with the mouse wheel, stars, line ends and labels of the galaxy and sector charts no longer land on the panel around the chart, where they stayed and smeared into trails as the view turned. The original draws its charts with the whole screen open to them, which is harmless at its fixed viewing distance; zoomed in, what the chart draws outside its window is now taken off again. At the original's distance nothing changes.
- People talk with their mouths again: while a line is spoken, the speaker's figure on the screen plays its talking pictures and goes back to rest when the voice ends, as in the original (the bridge crew, and anyone else on the screen who speaks). The bridge crew are now tied to their figures on the bridge as in the original, and let go when the bridge is left.

## 0.2.1-alpha

- Space combat works with the earlier English release of the game (the CD without STTNG.DIR, whose STTNG.OVL is 1,999,939 bytes). Before, combat ended the moment it began with "Combat stopped: memory fc56007c outside the arena (write)" (GitHub issue #3). The native combat keeps the original program's settings at the places the 1.01a release has them; the earlier release has them elsewhere, so OpenAFU now moves them into 1.01a's places when a battle starts. With a release OpenAFU does not know yet, combat says so plainly instead of a memory error, and the log names the game program's release when the first battle starts.
- Away missions: on a close-up screen (for example the transporter console on Cymkoe IV) the away team no longer stays standing over the picture. As in the original, the team's pictures are hidden while a close-up is shown.

## 0.2.0-alpha

- OpenAFU now runs the game in its own engine instead of running the original program in an emulator. `openafu.exe` is this new engine. The emulator version is kept for developers as `openafu-emu`. It now always shows the original game exactly as it was, with no graphics-card drawing or other enhancements; those are in `openafu` only.
- The launcher: shown on every start. Its GAME SOURCE page asks for the game's folder, CD drive or CD image, checks it at once and remembers it (CD images are read in place, as before); with a working copy remembered it opens ready, and ENGAGE or Enter starts the game. Holding Shift is no longer needed.
- The launcher's ENHANCEMENTS page: Classic or Enhanced drawing. Enhanced draws the window with the graphics card (OpenGL 3.3). Without OpenGL 3.3 OpenAFU uses Classic by itself, and the log says which drawing is in use.
- Enhanced drawing, space combat: the ships, beams and shields are drawn by the graphics card at your screen's resolution, with smooth edges (4× or 8×), shapes placed between pixels and perspective-correct textures, using the game's own models, textures, lighting and colours. The panels and text stay the original art on top. Each of these has its own switch on the ENHANCEMENTS page. The game, its timing and saved games are exactly the same as in Classic.
- Enhanced drawing, space combat, full colour: light, distance haze and see-through parts worked out in millions of colours from the same rules the game's 256-colour tables were made with, so hulls are shaded without bands, with the light worked out for every point from the ships' own shapes and lights; textures smoothed up close and blended down with distance (no sparkle), sharp on slanted surfaces; shields and other see-through texture parts with soft edges. Each can be switched off on the ENHANCEMENTS page.
- Astrogation: hold the left button on the star chart and drag to turn the view with the pointer (it also stops the automatic turning). A click without dragging picks a place exactly as before, now when the button comes up. Works in Classic and Enhanced drawing; saved games keep whole degrees, as the original.
- Enhanced drawing, space combat: the stars are fine round points that glide smoothly between pixels as the view turns.
- Enhanced drawing, astrogation: the galaxy and sector charts are drawn by the graphics card at your screen's resolution: fine smooth grid and course lines, round stars, smoothed pictures of stars, ships and stations, all exactly where they are. The mouse wheel zooms the chart (clicks pick what you see), the charts turn smoothly instead of a degree at a time, and far parts can fade. Each has its own switch in the new STAR MAPS group on the ENHANCEMENTS page; the game and saved games are unchanged.
- Enhanced drawing, astrogation: the turning planet is drawn by the graphics card as a round sphere at your screen's resolution, from the very surface the original makes, with a smooth edge, a smoothed surface and gliding spin. Switches in the new PLANETS group.
- Extras not in the original: GLOW in combat (phasers, torpedoes, engines and explosions glow; the panels do not); a planet's SUNLIGHT with a night side, its RELIEF, and an ATMOSPHERE rim on worlds with air.
- NEW TEXTURES: hull pictures of your own, from a `textures` folder beside OpenAFU, used in place of the game's (any size); OpenAFU can save the game's pictures there for you to start from. None come with it.
- The ENHANCEMENTS page shows what the setting under the pointer does at the top, so all groups fit beside the EXIT and ENGAGE buttons.
- Every enhancement is now on unless you turn it off, the extras (glow, new textures, planet sunlight, relief, atmosphere, depth fade) included. `openafu.ini` keeps only the switches you changed, so the rest follow the defaults; the launcher's DEFAULTS button turns every switch back on (Classic or Enhanced stays as chosen).
- The ENHANCEMENTS page is divided into sections, each with its own tab: GRAPHICS for now, so that later enhancements that are not about drawing get sections of their own.
- F1 in space combat, Classic drawing: the original's options screen, which was missing ("routine 97e30 not supplied"). Key reassignment, stars, resolution, radar, rendering detail (Gouraud shading and texture mapping), DEFAULT / CANCEL / USE and the turning ship, exactly as the original, checked against it; it reads and writes `savegame\options.dat` as the original does, and the battle is paused while it is open.
- F1 in space combat, Enhanced drawing: OpenAFU's own options menu over the paused battle, in the launcher's style. Its pages: each section of the enhancements (every switch of the ENHANCEMENTS page), BATTLE (the original's rendering detail, stars, radar and 3D resolution) and CONTROLS (the sixteen flight keys; click one, press its new key). Changes take effect at once: the switches are saved in `openafu.ini`, the battle settings and keys in `savegame\options.dat` as the original saves them.

## 0.1.2-alpha

- Fixed a freeze: the game could get stuck on a black screen, for example when moving to another screen on an away mission. It happened when OpenAFU skipped one of the game's waiting loops just as the game briefly paused its interrupts; nothing could then wake it up. OpenAFU now only skips waiting while interrupts are on.
- Other game versions (for example the German 1.0a): OpenAFU now finds the game's clock in any version of the program. Before, it watched the place where the English 1.01a keeps it, which in other versions holds something else. Waiting screens now skip properly there, and the game gets the processor time it expects.
- The log says where the game clock was found.

## 0.1.1-alpha

- Works with CD releases that have no STTNG.DIR next to STTNG.ZIP: OpenAFU now makes that file itself, in memory, from STTNG.ZIP. Before this, it said "the CD's STTNG.ZIP and STTNG.DIR are missing".
- If the game program is a version OpenAFU doesn't know, space combat is left to the game's own drawing instead of risking a crash. The log says which program version was found.

## 0.1.0-alpha (first test release)

- Runs the original *A Final Unity* (`STTNG.OVL`) in OpenAFU's own x86/DOS environment, with no DOSBox needed.
- Finds the game by itself in a folder, a CD drive, a CD image (`.cue`/`.bin`/`.iso`) or the GOG release. You choose it on the first start; hold Shift while starting to choose again.
- Space combat is drawn by the graphics card (OpenGL 3.3) at the window's resolution, with smoothed edges. It uses the original textures, lighting and colours. Switch it off with `hires3d=0`.
- The title card can be skipped with any key or click. The logo and films still play. To keep the original behaviour, use `skip_title=0`.
- Resizable window and borderless fullscreen (F11 or Alt+Enter).
- Sound Blaster music, sound effects and speech.
- Saves, settings and logs are kept next to the program. F12 takes a snapshot for bug reports.
- Windows (64-bit); Linux (experimental, untested).
