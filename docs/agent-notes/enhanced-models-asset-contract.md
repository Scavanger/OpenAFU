# Enhanced ship models: asset contract for modellers (2026-12-19)

How external ship models must be prepared and exported so that OpenAFU can use them in enhanced
tactical combat and in real-time cinematics. Everything here is backed by the engine code that
exists now (`src/enhance/*`, `src/platform/model_renderer.*`, the model viewer). Where something is
reserved for a later stage it is marked **(reserved)**.

The model files are artwork with their own licences, separate from the engine's GPL. They live in
the repository under `assets/Enhancements` (each ship folder with its licence, credits and change notice)
and are copied beside the program into `Enhancements` when it is built and packaged; they are never built
into the executable. The Enterprise-D ("Big D" by Chris Kuhn, CC BY-NC-SA 3.0) is the first.

## 1. Checklist

1. Blender scene units: Metric, Unit Scale 1.0. One Blender unit is one metre. Build the ship at
   its real size. The Enterprise-D is about 642 m long.
2. Bow towards Blender's **−Y**, dorsal (top) towards **+Z**, port side towards **+X**.
3. Put the object origin (pivot) where the game turns the ship. For the Enterprise-D, use the values in §4.
4. Apply rotation and scale on every object (Ctrl+A) unless a part is meant to animate about its own pivot.
5. Use only the Principled BSDF with image textures (see §8). Name glowing materials `EM_<Group>` (§9).
6. Put each detail level under an Empty named `LOD0`, `LOD1`, `LOD2` (§11).
7. Add Empties named `AP_<Kind>_<Label>` for weapon, engine, shield, damage and shuttle points,
   outside the LOD Empties (§10).
8. Export as **glTF Binary (.glb)** with the settings in §15. Tick **+Y Up** and **Tangents**.
9. Check the result: drag the `.glb` (or the ship folder) onto `openafu-modelview.exe`. Its report
   lists every problem found. Fix the warnings, then tune the emission in `ship.json` (§13).

## 2. Two models per ship

| | Tactical model (`tactical.glb`) | Cinematic model (`cinematic.glb`) |
|---|---:|---:|
| LOD0 triangles (target, not a hard limit) | 15,000–25,000 | 200,000–400,000 |
| Further LODs (recommended) | LOD1 ~5,000–8,000, LOD2 ~1,500–2,500 | LOD1 ~60,000 (optional) |
| Textures | 1K–2K | up to 4K |
| Windows | emission texture | detailed emission texture |
| Engines | simple glow (emission groups) | glow with emission patterns and animation |
| Running lights | can share a group | one object per light, individually controlled (§9) |
| Shadows | optional (off by default) | dynamic |

Both files of a ship **must** share the same origin, axes, scale, attachment names and emission
group names. Then either file can stand in for the other, and a cinematic can cut to tactical
framing without anything jumping. If one file is missing, the engine uses the other.

The asset checker warns above 50,000 triangles (tactical LOD0), 800,000 (cinematic LOD0), above 2K
textures in a tactical model and above 4K in any model.

## 3. Coordinate systems

| | Blender (as modelled) | glTF file (as exported, +Y Up) | Original game (`render3d.cpp`) |
|---|---|---|---|
| Forward (bow) | −Y | +Z | +z |
| Up (dorsal) | +Z | +Y | −y (the game's y points down) |
| Port | +X | +X | −x (the game's x points to starboard) |
| Handedness | right | right | right |
| Units | metres | metres | game units (≈ metres for the Enterprise; see §5) |

The exporter converts Blender to glTF: glTF (x, y, z) = Blender (x, z, −y). The engine converts glTF
to the game by turning half a circle about the forward axis: game = (−x, −y, z)
(`afu::enhance::gltf_to_game`). That is a pure rotation, so no mirroring happens anywhere. A
model that looks right in Blender looks right in the game.

Seen in Blender's Front view (numpad 1), the ship faces you with its port side on your right.

## 4. Origin and pivot

The origin is the point the game positions and turns the ship about. Put the Blender object origin
of every part's parent (or of the single joined object) there, and keep every LOD and attachment
relative to it.

**Enterprise-D.** The original game model (`ENTERPRS.3DV`) has its pivot well forward of the stern.
Measured from the game's own vertex data, in Blender coordinates around the pivot:

| Extent of the original model | Blender coordinate |
|---|---|
| Bow (forward tip of the saucer) | Y = −350.9 m |
| Stern (aft caps of the nacelles) | Y = +290.2 m |
| Top of the saucer | Z = +55.1 m |
| Bottom of the secondary hull | Z = −77.2 m |
| Port / starboard edge of the saucer | X = ±232.7 m |

So the original's pivot is 350.9 m aft of the bow, 290.2 m forward of the nacelle caps and 55.1 m
below the top of the saucer, on the centre line. A new model whose proportions differ from the 1995
model should still put its pivot on the centre line at about that place: about 54.7 % of the length
back from the bow, level with the underside of the saucer.

If the pivot cannot be matched exactly, `ship.json` can correct it (`fit`, §13). The checker prints
the model's bounding box so the two can be compared.

## 5. Units and scale

- Model in real metres (Unit Scale 1.0). Cinematic scenes use metres too, so ships, planets and
  cameras relate correctly.
- The original game's ships are **not** all at real scale. The Enterprise model is 641.1 units long,
  close to 642 m, but the shuttle model is 68.7 units long. For tactical combat the visual
  replacement should cover the same space as the original, because weapons, hits and the targeting
  box still use the original geometry. `ship.json` → `fit` scales the tactical model to the
  original's size. Cinematics always use the real size.

The original models the game uses (sizes from the game files, in game units, glTF axes):

| Original model file | Suggested folder | Wide (X) | High (Y) | Long (Z) |
|---|---|---:|---:|---:|
| `enterprs.3dv` | `Enterprise-D` | 465.4 | 132.3 | 641.1 |
| `romulan.3dv` | `Romulan-Warbird` | 806.4 | 329.3 | 1094.6 |
| `garidian.3dv` | `Garidian-Warbird` (same geometry as the Romulan, own textures) | 806.4 | 329.3 | 1094.6 |
| `klingon.3dv` | `Klingon-Bird-of-Prey` | 102.4 | 45.3 | 88.7 |
| `klingon2.3dv` | `Klingon-Bird-of-Prey-2` (more detailed variant) | 123.4 | 55.8 | 88.7 |
| `ferengi.3dv` | `Ferengi-Marauder` | 258.6 | 56.3 | 283.4 |
| `chodak.3dv` | `Chodak` | 513.5 | 344.7 | 1063.5 |
| `shuttle.3dv` | `Shuttle` | 56.8 | 13.6 | 68.7 |
| `probe.3dv` | `Probe` | 6.6 | 5.0 | 12.2 |
| `starbase.3dv` | `Starbase` | 12,707 | 17,208 | 12,707 |

Other `.3dv` files (`shield*.3dv`, `phaser.3dv`, `photon.3dv`, `*board.3dv`, `bx.3dv`) are effects and
markers, not ships. Wrecks use `<ship>.pc1`…`.pc6` debris models, which stay original for now.

## 6. File format

- **glTF 2.0 binary (`.glb`)**, one self-contained file per variant with the textures embedded.
  A `.gltf` with separate files also loads, but `.glb` is the format to deliver.
- Loader: cgltf 1.15 (MIT). Images: stb_image (PNG and JPEG).

| glTF extension | Support |
|---|---|
| `KHR_materials_emissive_strength` | **Supported.** Blender writes it when Emission Strength > 1. |
| `KHR_materials_unlit` | Supported (drawn with no lighting). |
| `KHR_mesh_quantization` | Supported. |
| `KHR_texture_transform` | Read but ignored, with a warning. Apply UV changes in Blender. |
| `KHR_draco_mesh_compression`, `EXT_meshopt_compression` | **Not supported.** A file that requires them is refused. Untick Compression. |
| `KHR_texture_basisu` (KTX2) | Not supported: the texture shows white. Use PNG or JPEG. |
| Other `KHR_materials_*` (clearcoat, transmission, sheen, volume, …) | Ignored (warning). |
| Specular-glossiness (old workflow) | Not supported (warning). Use metallic-roughness. |
| Shape keys (morph targets), armatures (skins) | Ignored (warning). Use object (node) animation. |
| Cameras and lights in the file | Ignored. Scenes define their own. |

## 7. Meshes

- Triangles only. The exporter triangulates. Point and line primitives are skipped.
- **Normals:** export them. Custom split normals and auto smooth are honoured. A mesh without
  normals is drawn flat, with a warning.
- **Tangents:** tick *Tangents* in the export, so the normal maps match Blender (MikkTSpace). Without
  them the engine works tangents out itself (a warning lists the meshes).
- **UV maps:** UV map 0 is the main one. A second UV map (UV 1) can carry occlusion or detail
  textures. Each texture can choose its UV map in Blender's node setup.
- **Vertex colours** (`COLOR_0`) multiply the base colour. Export them only if the material uses them.
- Apply modifiers in the export. Remove loose edges and points.
- Index count per part is unlimited (32-bit indices). Keep the number of separate objects reasonable
  (each object × material is one draw call). A tactical model should be under about 40 draw calls.

## 8. Materials and textures

Use Blender's **Principled BSDF** only. The exporter maps:

| Principled BSDF input | glTF | Texture colour space in Blender |
|---|---|---|
| Base Color (× texture) | `baseColorFactor` × `baseColorTexture` | **sRGB** |
| Alpha | alpha of the base colour | (part of the base colour image) |
| Metallic, Roughness | `metallicFactor`, `roughnessFactor` × metallic-roughness texture | **Non-Color** |
| Normal (via a *Normal Map* node, Tangent Space) | `normalTexture` (+ strength) | **Non-Color** |
| Occlusion (via the *glTF Material Output* node) | `occlusionTexture` (+ strength) | **Non-Color** |
| Emission Color (× texture) and Emission Strength | `emissiveFactor`, `emissiveTexture`, `KHR_materials_emissive_strength` | **sRGB** |

**Channel packing (ORM).** The engine reads glTF's standard packing:

| Channel | Meaning |
|---|---|
| R | ambient occlusion (1 = open, 0 = fully occluded) |
| G | roughness |
| B | metallic |

Author one ORM image per material set and split it with a *Separate Color* node: G → Roughness,
B → Metallic, R → the Occlusion input of a *glTF Material Output* node. Blender's exporter then
writes the single image once. (Separate roughness and metallic images also work. The exporter
packs them, but at the cost of a re-encode.)

**Normal maps** use the OpenGL convention (+Y up, the "green up" maps Blender bakes). DirectX
("green down") maps must be converted (invert G) before export.

**Formats:** PNG for data maps, anything with alpha and emission maps. JPEG (quality ≥ 90) only for
base colour without alpha. Use sizes that are powers of two (1024, 2048, 4096); others work but
filter less well, and the checker warns. The engine makes mipmaps and uses anisotropic filtering.
The *texture quality* setting halves oversize images when they load, so ship the full resolution.

**Alpha:**

- Cut-out parts (grilles, antennae cards): glTF `MASK`. In Blender 4.2 and later, use *Render Method:
  Dithered* with the alpha going through a clip (Math *Greater Than*). In older Blender, use *Blend
  Mode: Alpha Clip*. The default cutoff is 0.5.
- See-through parts (windows of the observation lounge, the bridge dome): glTF `BLEND` (*Render
  Method: Blended*, or Alpha Blend). These are drawn after the solid parts, sorted back to front,
  and cast no shadows.
- Double-sided: untick *Backface Culling* for parts seen from both sides (thin plates). Everything
  else should be single-sided with outward normals.

**Recommended texture names** (inside the `.glb` the names are kept and shown by the checker):
`EntD_<Part>_<Map>_<Size>.png`, e.g. `EntD_Saucer_BaseColor_4K.png`, `EntD_Saucer_ORM_4K.png`,
`EntD_Saucer_Normal_4K.png`, `EntD_Saucer_Emission_4K.png`.

## 9. Emission groups (lights the engine can control)

Every glowing surface belongs to an **emission group**, which the engine can dim, brighten, tint
and animate at run time: in tactical combat (e.g. engines at warp) and in cinematics (tracks).

How a surface gets its group (first that applies):

1. An object (node) named `EM_<Group>`, or any object under it: the group of everything below it.
   This is how single lights are controlled one by one.
2. A material named `EM_<Group>`.
3. A custom property `afu_emission = "<Group>"` on the material (tick *Custom Properties* in the
   export).

Blender's duplicate suffix (`.001`) is ignored, so `EM_NavLight_P_01.001` is the group
`NavLight_P_01`. Group names use letters, digits and underscores, and case matters.

The glow itself comes from the material: Emission Color × Emission Strength × emission texture. The
group's level multiplies it (`ship.json`, then scenes). A material in a group must have an emission
colour or texture, or it can never glow (the checker warns).

Materials that glow but are in no group (for instance small panel lights) always glow at their
exported strength.

**Reserved groups.** Use these exact names where the ship has the part. Patterns with `*` show
where you may add your own suffixes.

| Group | Part |
|---|---|
| `Nacelle_P`, `Nacelle_S` | port / starboard warp nacelle field grilles |
| `Bussard_P`, `Bussard_S` | port / starboard Bussard collectors |
| `Deflector` | main deflector dish |
| `Impulse_Main` | main impulse engine |
| `Impulse_Saucer*` | saucer impulse engines (`Impulse_Saucer_P`, `Impulse_Saucer_S`) |
| `Impulse_Stardrive*` | the stardrive (battle) section's impulse engines, if separate |
| `Windows*` | illuminated windows (split as you like: `Windows_Saucer`, `Windows_Stardrive`, …) |
| `NavLight_P*`, `NavLight_S*`, `NavLight_*` | navigation lights: red port, green starboard, others (white) |
| `Strobe*` | anti-collision strobes |
| `ShuttleBay*` | shuttle bay lighting (`ShuttleBay_1`, `ShuttleBay_2`, …) |
| `Tractor*` | tractor beam emitters (`Tractor_Fwd`, `Tractor_Aft`) |

For "individually controlled" running lights in the cinematic model, make each light its own object
named for instance `EM_NavLight_P_01`, `EM_NavLight_P_02`, `EM_Strobe_Dorsal`, `EM_Strobe_Ventral`. They
can share one material. `ship.json` and scenes address one light by its full name or many by a
pattern (`NavLight_*`).

**Brightness guide.** The values are linear and relative to the default sun of intensity 4. Start
with these Emission Strengths and tune them in the viewer: windows 1–3, nacelle grilles 2–6,
Bussards 3–8, deflector 2–4, impulse 2–5, navigation lights 4–8, strobes 10–20. Values above about
1.0 bloom. Final per-group levels belong in `ship.json`, not in the `.glb`, so they can be tuned
without re-exporting.

**Other factions** use the same mechanism with their own names: `Engine_*`, `Wingtip_*`, `Cloak*`,
`Weapon_*`. Any group name works. Only the reserved ones above have a meaning the engine knows.

## 10. Attachment points

Named points on the ship for effects: where phasers start, torpedoes launch, engines glow, damage
burns and shuttles leave. They are **Empties** (Blender: *Add → Empty → Single Arrow*) named
`AP_<Kind>_<Label>`.

- **Position:** the empty's origin.
- **Direction:** the empty's arrow (its local +Z in Blender) points the way the effect goes: out of
  the phaser strip, out of the torpedo tube, aft out of an engine, out of the hull for damage, out of
  the bay for shuttles. In the engine this is the node's local +Y.
- **Roll reference:** the empty's local +Y in Blender (local −Z in glTF), for effects that need an up.
- **Scale:** ignored, except for `AP_Shield_*` (reserved, see below).
- Put attachments **outside** the LOD Empties. Parent them to the ship root or to a single Empty
  called `Attachments`, so every LOD shares them. If an attachment rides on an animated part (a
  rotating sensor), parent it to that part.
- Names must be unique. The checker warns about duplicates and unknown kinds.

**Kinds** (the engine knows these; others are kept but unused):

| Kind | Use | Enterprise-D names to provide |
|---|---|---|
| `Phaser` | phaser array emitter points (several along each array, so the engine can pick the one nearest the target) | `AP_Phaser_SaucerDorsal_01…`, `AP_Phaser_SaucerVentral_01…`, `AP_Phaser_StardriveVentral_01…`, `AP_Phaser_StardriveDorsal_01…`, `AP_Phaser_Aft_01…` |
| `Torpedo` | torpedo launchers | `AP_Torpedo_Fwd`, `AP_Torpedo_Aft` (add `_01`, `_02` for several tubes) |
| `Tractor` | tractor beam emitters | `AP_Tractor_Fwd`, `AP_Tractor_Aft` |
| `Engine` | engine effects: warp glow, impulse exhaust, Bussard | `AP_Engine_Nacelle_P`, `AP_Engine_Nacelle_S`, `AP_Engine_Bussard_P`, `AP_Engine_Bussard_S`, `AP_Engine_Impulse_Main`, `AP_Engine_Impulse_Saucer_P`, `AP_Engine_Impulse_Saucer_S` |
| `Shield` | shield impacts | `AP_Shield_Centre` (the shield bubble's centre). **(reserved)** The empty's scale (× 1 m) as the bubble's radii. |
| `Damage` | damage effects (fire, venting, sparks), arrow along the hull's outward normal | `AP_Damage_01` … `AP_Damage_24`, spread over saucer, neck, secondary hull and nacelles |
| `Shuttle` | shuttle launch positions, arrow = launch direction | `AP_Shuttle_Bay1` (main, aft saucer), `AP_Shuttle_Bay2`, `AP_Shuttle_Bay3` |
| `Camera` | anchor points for cinematic cameras | `AP_Camera_Bridge`, `AP_Camera_Nacelle_P`, … (optional) |
| `Light` | **(reserved)** point lights on the hull for cinematics | (optional) |

Until tactical effects are moved onto these points (a later stage), beams and torpedoes in combat
still start where the original game starts them. The points are used by the viewer (P shows them)
and by cinematics now.

## 11. Levels of detail

- Make an Empty named `LOD0` and parent the most detailed meshes to it, `LOD1` for the next and so
  on (`LOD0`…`LOD9`, no gaps). Each LOD is a complete ship.
- Meshes outside every LOD Empty are drawn at every LOD. Use this only for small shared parts,
  never for the hull.
- Nested hierarchies inside a LOD are fine (e.g. `LOD0 → Saucer → Bridge`).
- A file without LOD Empties is one LOD.
- When the engine switches LOD is set per variant in `ship.json` (`lods`, §13). The rule is by the
  part of the view's height the ship covers (`min_screen`), so it works at any resolution, or by
  distance. Defaults without rules: LOD0 while the ship covers ≥ 25 % of the view's height, LOD1
  ≥ 7 %, LOD2 ≥ 2 %, then the last LOD.

## 12. Animation

- **Object (node) transform animation only:** location, rotation and scale keyframes on objects or
  Empties. Each Blender action exported becomes a glTF animation with the same name. With *Group
  by NLA Track*, the NLA track names become the names.
- Linear, constant (step) and Bézier (exported as cubic spline) interpolation are supported.
- Name animations by what they show: `Bussard_Spin`, `ShuttleBay1_Open`, `Sensor_Rotate`.
- `ship.json` → `"animations": { "idle": ["Bussard_Spin"] }` names the ones that loop by
  themselves. Scenes can start any animation by name.
- Not supported: armatures, shape keys, drivers, constraints (bake them to keyframes first).
- Glow that pulses or blinks should not be animated in Blender. Use emission groups with patterns
  in `ship.json` instead (§13), which work in combat and cinematics alike.

## 13. `ship.json`

One per ship folder. Plain JSON. `//` and `/* */` comments are allowed. Errors are reported with
line and column.

```jsonc
{
  "format": "openafu-ship",
  "version": 1,
  "name": "Enterprise-D",                   // shown in tools; scenes refer to the ship by this or the folder name
  "faction": "Federation",
  "class": "Galaxy",
  "registry": "NCC-1701-D",
  "replaces": ["enterprs.3dv"],             // original model files replaced in tactical combat (empty: cinematics only)
  "length_m": 642.5,                        // real length; the checker compares the model with it
  "variants": {
    "tactical": {
      "file": "tactical.glb",
      "lods": [                             // first rule that fits wins; past the last, the last LOD
        { "lod": 0, "min_screen": 0.25 },   // LOD0 while the ship covers >= 25 % of the view's height
        { "lod": 1, "min_screen": 0.07 },
        { "lod": 2 }
      ],
      "lod_bias": 1.0                       // > 1 keeps detailed LODs longer
    },
    "cinematic": { "file": "cinematic.glb" }
  },
  "fit": {                                  // tactical only: matching the original game model
    "mode": "original_length",              // none | original_length (scale to the original's length) | original_bounds (scale and centre on its box)
    "scale": 1.0,                           // extra factor after fitting
    "offset": [0, 0, 0],                    // metres, model axes (glTF: +X port, +Y up, +Z forward)
    "rotate_deg": [0, 0, 0]                 // yaw, pitch, roll corrections
  },
  "emission": {                             // per group or pattern ('*'); a number is a steady strength
    "Windows*":      { "strength": 1.0, "colour": [1.0, 0.93, 0.82] },
    "Nacelle_*":     { "strength": 1.0, "pattern": "pulse", "period": 4.0, "min": 0.85 },
    "Bussard_*":     { "strength": 1.0, "pattern": "flicker", "min": 0.9 },
    "Deflector":     1.0,
    "Impulse_*":     1.0,
    "NavLight_*":    { "strength": 1.0, "pattern": "blink", "period": 2.0, "duty": 0.6 },
    "Strobe*":       { "strength": 1.0, "pattern": "strobe", "period": 1.6, "duty": 0.04, "flashes": 2 },
    "ShuttleBay*":   0.6,
    "Tractor*":      0                      // dark until a tactical event or a scene lights it
  },
  "animations": { "idle": ["Bussard_Spin"] },
  "tactical":  { "shadows": false, "emission_scale": 1.0 },
  "cinematic": { "shadows": true,  "emission_scale": 1.0 }
}
```

Emission patterns: `steady`; `pulse` (sine between `min` and 1 over `period`); `blink` (on for
`duty` of the `period`); `strobe` (`flashes` short flashes of `duty` each, at the start of every
`period`); `flicker` (repeatable noise between `min` and 1). `phase` (seconds) shifts any pattern.
Several matching entries multiply. A group with no entry glows at its exported strength.

`Models/mapping.json` (optional) overrides which folder replaces which original model, or keeps an
original (`null`):

```json
{ "enterprs.3dv": "Enterprise-D", "garidian.3dv": null }
```

## 14. Folder layout

`Enhancements` sits beside `openafu.exe` in the game folder (for this PC: `OpenAFU-game\Enhancements`). In
the source it is `assets/Enhancements`, copied there by the build. Without it, or with a ship missing or
broken, the game draws the original models as before.

```text
Enhancements/
    Models/
        mapping.json                 (optional)
        Enterprise-D/
            ship.json
            tactical.glb
            cinematic.glb
            README.md                (author, source, licence and changes of the artwork)
        Romulan-Warbird/
        Klingon-Bird-of-Prey/
    Cinematics/
        warpout1.json                (replaces WARPOUT1.FVF; see cinematic-format.md)
    Environments/                    planet and backdrop textures used by scenes
    Planets/                         shaders that paint a scene's planets (cinematic-format.md)
    Effects/                         (reserved)
    Credits/                         (reserved: shown with the game's credits)
```

## 15. Blender export settings (Blender 4.2 LTS and later; 3.6 similar)

*File → Export → glTF 2.0 (.glb/.gltf)*:

| Panel | Setting |
|---|---|
| Format | **glTF Binary (.glb)** |
| Include | Limit to *Selected Objects* (select the ship's root, LOD Empties, attachments) or *Visible Objects*; **Custom Properties ✓** (for `afu_emission`); Cameras ✗; Punctual Lights ✗ |
| Transform | **+Y Up ✓** |
| Data → Mesh | **Apply Modifiers ✓**, UVs ✓, **Normals ✓**, **Tangents ✓**, Attributes ✗, Loose Edges ✗, Loose Points ✗ |
| Data → Mesh → Vertex Color | *None*, unless the materials use colour attributes |
| Data → Material | Materials: *Export*; Images: *Automatic* (PNG / JPEG); JPEG quality ≥ 90 |
| Data → Shape Keys / Skinning / Armature | ✗ |
| Data → Compression | **✗ (no Draco)** |
| Animation | ✓ if the ship has animations (Mode: *Actions*; *Optimize Animation Size* ✓) |

Before exporting: Scene Properties → Units: Metric, Unit Scale 1.000, Length: Meters. Apply transforms.
Check that the origin is at the pivot (§4).

## 16. Example hierarchy

```text
Enterprise-D                       (Empty at the pivot; optional root)
├── LOD0
│   ├── Saucer                     materials: Hull_Saucer, EM_Windows_Saucer
│   ├── Saucer_Bridge
│   ├── BridgeDome                 material: Glass (BLEND)
│   ├── Neck
│   ├── Stardrive                  materials: Hull_Stardrive, EM_Windows_Stardrive
│   ├── Deflector                  material: EM_Deflector
│   ├── Nacelle_P                  materials: Hull_Nacelle, EM_Nacelle_P
│   │   └── BussardRotor_P         material: EM_Bussard_P (animated: Bussard_Spin)
│   ├── Nacelle_S                  materials: Hull_Nacelle, EM_Nacelle_S
│   │   └── BussardRotor_S         material: EM_Bussard_S
│   ├── ImpulseMain                material: EM_Impulse_Main
│   ├── EM_NavLight_P_01           (each light its own object; shared material NavLight_Red)
│   ├── EM_NavLight_S_01
│   ├── EM_Strobe_Dorsal
│   └── EM_ShuttleBay_1            (bay interior glow)
├── LOD1                           (same parts, fewer triangles, same group names)
├── LOD2
└── Attachments
    ├── AP_Phaser_SaucerDorsal_01 … _12
    ├── AP_Phaser_SaucerVentral_01 … _12
    ├── AP_Torpedo_Fwd, AP_Torpedo_Aft
    ├── AP_Tractor_Fwd, AP_Tractor_Aft
    ├── AP_Engine_Nacelle_P, AP_Engine_Nacelle_S, AP_Engine_Bussard_P, AP_Engine_Bussard_S
    ├── AP_Engine_Impulse_Main
    ├── AP_Shield_Centre
    ├── AP_Damage_01 … AP_Damage_24
    └── AP_Shuttle_Bay1, AP_Shuttle_Bay2, AP_Shuttle_Bay3
```

A procedural ship built the same way (made by code, no third-party art) is in the viewer (press T).
`afu-asset-check --make-test-assets <folder>` writes it as a complete example `Enhancements` folder,
with `ship.json`, two `.glb` files and a scene.

## 17. Checking a model

- **OpenAFU Model Viewer** (`openafu-modelview.exe`): drag a `.glb`, a ship folder or `ship.json` onto
  the program or its window. It shows the model with the game's renderer and the checker's
  warnings on screen. Keys (H): LOD 1–4 / A, wireframe W, attachment points P, bounds B, views M
  (base colour, normals, roughness, metallic, occlusion, emission, LOD colours), light Shift+drag,
  bloom G, emission E, screenshot X (saved in `Screenshots` beside the program), V to switch
  tactical and cinematic.
- **afu-asset-check** (developers): the same report as text, for a folder, model, `ship.json` or scene.

## 18. For the engine (developers)

- Loading: `afu::enhance::load_model` (`src/enhance/model_asset.cpp`). Names are interpreted in
  `finish()`: `LOD<n>`, `EM_`, `AP_`, the `.001` suffix.
- Conversion to the game's frame: `gltf_to_game` (`math.h`). A tactical instance's world matrix is
  `game_object_matrix × R_z(180°) × fit`, where `fit` comes from `ship.json` and the original
  model's extents (§5 table, or read at run time from the model's submesh vertices).
- Emission level: `ShipConfig::emission_level` × the scene's or game's per-group levels × the
  settings' emission scale (`model_renderer.cpp`, `gather`).
