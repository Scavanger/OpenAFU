# Wide canvas in Enhanced mode

The original 640 × 480 room starts at (0, 0). Left of it, x is negative. Right of it, x starts at 640. The display is always 480 logical rows high. At 21:9 the canvas spans x = -240 through 879. The margins use complete logical columns, with a defensive limit of 4096 columns total for extremely short windows.

## Adding a screen

Use `sprite::Layout::bounds` to choose Room, Canvas, Left or Right. Bounds have an inclusive start and an exclusive end. Use the same placed rectangle for drawing and hit testing. A screen that wants a control in a margin must route its click before the room fallback in `game.cpp`. The current margins accept floating boxes and their scroll buttons. Fixed panels, pause screens and room scripts use their original coordinates.

## Rendering

The enhanced path copies the original room background, records the sorted sprite and effects pass, then records screen text, panels, windows and the pointer on the interface plane. Use `Canvas::put` for writes. A direct assignment to `pixels` alone bypasses the layer. A covered pixel stores its palette index plus one, so transparent pixels and opaque index zero are distinct. This also preserves coverage where a character matches the colour underneath.

The 640-wide CPU picture is still produced for transitions and reference tests. Engineering, the library computer and frozen transitions supply complete pictures through `Layers::replace`. Astrogation, tactical and films retain their dedicated presentation paths. Classic and Enhanced with Wide Canvas off have no recording planes.

The OpenGL shader resolves each plane against the current faded palette and combines them in RGB at drawable resolution. The initial layers keep the original pixel grid. A later character scaling pass can replace the actor sampling without changing layout or game coordinates. Preserve depth ordering and the overlay insertion point in `room.cpp`.

## Expanded conversation choices

Only the script runner's reply list uses `layout_expanded_choices`. Classic, `expandedchoices=off`, replay and holodeck lists use the original layout. The enhanced list works with `widecanvas=off` too. Wrapped rows store their script index and vertical offset. Number keys select by script index, independently of wrapping and scrolling. Reserve space for the original arrow art on overflow. A change of canvas width rebuilds the rows and tries to keep the first visible reply.

To test the bridge with an isolated English save, set `AFU_SAVE=0`, `AFU_SPEED=4`, `AFU_SWEEP_MANUAL_CHOICES=1` and point `AFU_SWEEP` at a file containing the following steps. The driver skips spoken lines and leaves replies to the normal controls.

```text
limit 90
wait 2
click 130 130
wait 40
end
```

Capture the list at 11000 ms. With `AFU_CLICK=12000,3050,0`, Picard should order Worf to lock phasers and hold fire. At 1120×480, clicking at (390,362) should select the same reply. With the feature off, the number key should leave the original list open.

## Checks

Use a copy of the save files under the build directory, with `AFU_SAVEDIR` pointing to that copy. Set `AFU_GLCHECK=1` to compare GPU window pixels with the reference picture and the side strips. The log reports mismatched frames and pixels. Readback is expensive, so leave it off during normal play.

- `AFU_WINDOW_SIZE=1120x480` tests 21:9. Also check 1920x1080 for fractional scaling, 1281x719 for odd dimensions and 640x800 for top and bottom bars.
- `AFU_LAYER_SHOT=1600,wide.bmp` saves the next layered window at 1600 ms. `AFU_SHOTS` still captures the reference picture and ends a test.
- With `AFU_SAVE=0`, startup skipped and the English new game, use `AFU_CLICK=1010,4103,303;1180,1740,234;1350,5740,234;1850,740,265` to drag the opening speech box to the right and advance the line from outside the room.
- Test the same save at 4:3 and with Wide Canvas disabled. The room should be usable even if the matching companion has negative coordinates.
