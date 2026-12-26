# USS Enterprise NCC-1701-D

**“Big D” by Chris Kuhn (Kuhn Industries)** · [Blend Swap #81407](https://www.blendswap.com/blends/view/81407) · [CC BY-NC-SA 3.0 Unported](https://creativecommons.org/licenses/by-nc-sa/3.0/)

Noncommercial fan art. The two adapted assets and their preview renders carry the same CC BY-NC-SA 3.0 license. Retain the author, source, license and change notice with any copies. No endorsement or grant of separate Star Trek franchise rights is implied.

The conversion uses Kuhn’s geometry and original textures. Changes include removing the interior set, reducing geometry for combat, transferring normals, deriving panel normals and illuminated cabins from the original masks, separating the insignia, replacing glass lighting with emissive materials, setting the ship scale, and adding attachment nodes.

OpenAFU changes (2026-12-19): the bow turned to +Z and the origin moved to the original game model's pivot (one node added above the ship; geometry and textures unchanged); the attachment nodes renamed from `HP_` to OpenAFU's `AP_<Kind>_<Name>` and turned so each points along its local +Y; the engine and light materials renamed to `EM_<Group>`, and the cabin-lit hull materials given an `afu_emission` group. Conversion script: `tools/assets/convert_entd.py`.

OpenAFU changes (2026-12-25), cinematic.glb only: the hull repainted from Kuhn's original masks (the first conversion had his light and dark paint swapped and outlined the panels), fewer cabins lit, and the registry on the pylons and under the saucer redrawn after photos of the show's filming models. Script: `tools/assets/paint_entd.py`.

## Files and use

| File | Use | Triangles | Hull maps |
| --- | --- | ---: | ---: |
| tactical.glb | Tactical combat (replaces the game's `enterprs.3dv`) | 22,037 | 2048 × 2048 |
| cinematic.glb | Real-time cinematics (fly-bys, arrivals, title shots) | 383,125 | 4096 × 4096 |
| ship.json | OpenAFU's description: what it replaces, fitting, emission controls | | |

Decoded on the graphics card with full mipmaps, the textures take about 176 MiB (tactical) and 927 MiB
(cinematic). These estimates assume four bytes per texel and full mipmaps.

## Conventions (OpenAFU asset contract)

glTF 2.0, metres, +Y up, bow +Z, port +X; origin at the pivot of the game's own `ENTERPRS.3DV`. Full
rules: `docs/agent-notes/enhanced-models-asset-contract.md` in the OpenAFU source.

| Original name | OpenAFU emission group |
| --- | --- |
| Warp_Port / Warp_Starboard | `Nacelle_P` / `Nacelle_S` |
| Bussard_Port / Bussard_Starboard | `Bussard_P` / `Bussard_S` |
| Deflector | `Deflector` |
| Impulse_Main | `Impulse_Main` |
| Impulse_Port / Impulse_Starboard | `Impulse_Saucer_P` / `Impulse_Saucer_S` |
| Nav_Port / Nav_Starboard / Nav_Strobe | `NavLight_P` / `NavLight_S` / `Strobe` |
| Hull_Upper / Hull_Lower / Hull_Drive / Rim_Windows (cabin lights) | `Windows_Upper` / `Windows_Lower` / `Windows_Drive` / `Windows_Rim` |

Attachment points (28): phasers `AP_Phaser_SaucerDorsal_P/S/Bow`, `AP_Phaser_SaucerVentral_P/S/Bow`,
`AP_Phaser_Pylon_P/S`; torpedoes `AP_Torpedo_Fwd/Aft`; tractor `AP_Tractor_Ventral`; engines
`AP_Engine_Nacelle_P/S`, `AP_Engine_Bussard_P/S`, `AP_Engine_Impulse_Main`, `AP_Engine_Impulse_Saucer_P/S`,
`AP_Engine_Deflector`; shields `AP_Shield_P/S/Bow/Stern`; damage `AP_Damage_Nacelle_P/S`, `AP_Damage_Bridge`,
`AP_Damage_Engineering`; shuttles `AP_Shuttle_Main`.

## TNG material study

This noncommercial adaptation of Chris Kuhn's Big D is offered under the same [CC BY-NC-SA 3.0 licence](https://creativecommons.org/licenses/by-nc-sa/3.0/). Both levels have revised hull paint, cabin illumination, simulated local light spill, collector and deflector maps, and material response. The registry UV minimum was corrected in the cinematic file's metadata. Existing geometry, UVs and attachments are unchanged. The GLBs retain the installed OpenAFU orientation and pivot.

## Miniature finish • second pass

This adaptation adds panel roughness, reflectivity, contact shading baked from the cinematic geometry, window recesses and varied lighting, textured pod hatches, a local wash near the underside registry and revised engine light maps. The original UV coordinates are retained. New UVs cover hatches, rim windows and warp strips, with new tangents for the hatch relief. The tactical paint and cabin maps remain 2K. Tactical normal maps use 1K and the combined occlusion, roughness and metallic maps use 512 pixels per side. Cinematic equivalents use 4K and 2K respectively. Ship lighting is simulated with emissive textures. Scenes are unchanged.

## Aft joint and fine hull detail

The revised models add a closed strip connecting the saucer and stardrive rims. The strip uses the existing Engineering_Recesses mesh and material. It adds 430 triangles for cinematic and 112 for tactical. All original positions, faces, UVs and attachment points remain intact. The hull paint, normal and roughness textures now include fine plate lines, staggered seams and variations in painted finish. The original window masks, registry, ship lighting and shared scene lighting are unchanged. Cinematic base colour uses high quality 4:4:4 JPEG. Both models retain PNG surface and lighting maps. These changes are covered by the same attribution and CC BY-NC-SA 3.0 terms above.

## Dorsal registry repair

Restored the clipped lower outlines of NCC-1701-D from Chris Kuhn’s original markings on the cinematic model. Refit the tactical upper lettering to the simplified saucer using 16 decal triangles in place of six. The tactical decal is centered between the cabin rows. Hull geometry, other markings and lighting remain unchanged. This adaptation retains the same CC BY-NC-SA 3.0 terms and credit.
