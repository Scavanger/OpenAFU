# Romulan warbird (hero version)

**“Star Trek - D'Deridex Class Warbird” by [Wholock](https://sketchfab.com/wholock)** · [Sketchfab](https://sketchfab.com/3d-models/star-trek-dderidex-class-warbird-4cd1e185eaa645b2ad3eeae31d0c5d0d) · licensed under [Creative Commons Attribution (CC BY 4.0)](https://creativecommons.org/licenses/by/4.0/) · **modified for OpenAFU**

The adapted model keeps Wholock's license. Retain the author, source, license and change notice with any copies. No endorsement by the author or grant of separate Star Trek franchise rights is implied.

## Changes to Wholock's model

- Uses the hull already prepared for the Garidian warbird: turned bow-forward, scaled, curved edges rounded, beak tip slightly blunted, glowing parts, attachment points and detail levels set up.
- The hard crease down the front of the head rounded into a soft curve, and the beak's tip cleaned up.
- Wholock's green paint kept, a little purer and brighter to match the game. The dark panel on the face is now hull green.
- Textures resampled to 4K (without AI) and given fine hull plating, with normal and roughness maps derived from them.
- Engines blue-cyan with a small green side panel, as on the game's viewscreen and in ROMVADE.FVF. Windows fewer and dimmer.
- In the detailed level, the inner faces of the wings and both engines have new hull plates, pipes and fittings, and a recessed grille with slats and ribs; the sides and back of the head have new hull plates cut from the supplied surface, and its window bands have new pictures with frames. All of these are made from formulas for OpenAFU, in this ship's own green and glow (`Animation-Handover/Garidian-Warbird/Tools/Inner-wing`: `romulan_textures.py`, then `inner_wing.py` with this model as the input). The outline, size and attachment points are unchanged.

## Files and use

| File | Use | Triangles (LOD0 / 1 / 2) | Hull maps |
| --- | --- | ---: | ---: |
| cinematic.glb | Real-time cinematics (the viewscreen's warbird and ROMVADE) | 447,012 / 229,268 / 36,030 | 4096 × 4096 |
| ship.json | OpenAFU's description. Replaces nothing in battle | | |

There is no battle version. The game's `romulan.3dv` stays in use there.

## Rebuilding

The Garidian `cinematic.glb` now has the rounded head as well. To repeat these steps exactly, use the earlier one in `Backups/Garidian-Warbird-before-seam-20261226` as the input; with the current one, leave out the `seam.py` step.

From `Animation-Handover/Romulan-Warbird/Tools` (Python with numpy and Pillow). `textures` is the texture folder of `Garidian-Warbird/Source/Wholock-DDeridex-Warbird-original.zip`.

    python bake.py ../../Enhancements/Models/Garidian-Warbird/cinematic.glb bake.npz
    python paint.py textures bake.npz ../Textures
    python build.py ../../Enhancements/Models/Garidian-Warbird/cinematic.glb ../Textures unseamed.glb
    python seam.py unseamed.glb ../Model/Romulan-Warbird/cinematic.glb
