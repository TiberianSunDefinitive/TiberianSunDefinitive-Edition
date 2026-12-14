# GPU material maps and the partial G-buffer (2026-11-15; built, never run)

Requests (the user's decisions): partial G-buffer for ground and vehicles ("yes"); lit vehicles may
change slightly once lit per pixel ("I guess yeah") but not in this run ("I don't want to break the
voxel rendering or completely denature it, we might need a demo somewhere"); ambient darkening in
bases and at cliff feet and coloured spill light from fires and Tiberium ("Yes"); buildings lit
through the generated light maps, not a proxy box.

GPU world view only (`Options.GpuWorld`). View off, compare and parity frames: nothing new runs
that changes a pixel. Render-only: no simulation state, no save or sync change, no simulation
random numbers, no GPU read-back. No switches or INI keys; every value is in `GpuMaterialLook`
(code/gpumaterial.h) and listed in section 7 (stage 1 additions in section 12.7). Tags: [V] read in the code, [E] estimate, [A]
assumption. Nothing was launched or seen: every look statement is unverified on screen.

Status of the six items:

| item | state |
|---|---|
| 1 assessment of the maps | done (section 1) |
| 2 bake tool and packs | done; full bake run (section 2) |
| 3 G-buffer, ground | done: target, terrain writes normal + material, light pass uses it (section 3) |
| 4 buildings / infantry / objects through their maps | done for structures and objects (normals, AO, spec as rain sheen) through a new material view; infantry neutral; emissive not shipped (section 4) |
| 5 ambient darkening and spill light | done (section 5) |
| 6 vehicles | option C done: GPU voxel vehicles write normal and lift as material 5 and are lit per pixel (section 6, gpu_lighting.md section 18) |
| stage 2 of the full light-map work (emissive glow) | done, built, not run: building windows, lamps and signs glow at night, in storms and in dark places; bake rule tightened; option row "Building lights at night" (section 13) |
| stage 1 of the full light-map work | done, built, not run: load log and counters, swaying trees, infantry and SHP units, smudges and Tiberium packs, dry-weather shine (section 12). Where sections 1 to 11 say infantry write nothing, rain is the only spec, or Tiberium, units and smudges are not baked, section 12 is the current state |

## 1. The maps, assessed

Looked at (crops of the review sheets, `modernization/exports`): buildings overview page 1
(civilian and tech rows: normals, AO, emissive, spec), the infantry light-map demo, the temperate
terrain-object demo (Fona, blue Tiberium tree), temperate ground tile normals and AO, temperate
cliff emissive and spec, the voxel normal and emissive sheets. Also read the inference code
(`tools/graphics/infer_normals.py`, `infer_light_maps.py`), which is the definition of the maps:

* Normals: a silhouette "inflation dome" (box-blurred mask, square root) mixed with the art's
  luminance as height, Sobel gradients. So every sprite is a pillow with luminance bumps on it:
  edges tilt outward, bright stripes read as ridges, dark seams as grooves.
* AO: cavity = how far a pixel's (dome + luminance) height sits below a wide blur of it, plus very
  dark pixels; floor 0.15.
* Spec: brightness^1.4 + local brightness pop + a cool-tint bonus, suppressed in dark pixels.
* Emissive (sprites, tiles): saturated bright colour (max > 0.62, saturation > 0.28) plus
  near-white pixels next to it. Voxels: palette 240..254 plus local hot spots.
* Height: 0.5 dome + 0.5 luminance (+ an upward ramp for upright sprites).

What each map is good for, and how far to trust it:

| map | buildings | terrain objects | infantry | terrain tiles | voxels |
|---|---|---|---|---|---|
| normals | medium: outlines, roof edges, panel lines and pipes catch light sensibly; flat-painted shading and baked shadows read as bumps; no real roof/wall direction | medium-low: trees become rounded blobs (plausible for foliage), trunks fine | low: 10 to 15 px sprites, the dome dominates (a pillow per man) | low: every diamond becomes a pillow with a bevel at its edge, i.e. a seam at every tile border | not used: real normals exist |
| AO | low-medium: mostly white, darkens seams, recesses and dark windows; baked shadows read as cavities | medium (crowns, between branches) | very low (nearly all white) | low (white, a few specks) | n/a |
| spec | low-medium: bright metal and white panels light up, but so do white walls and snow-coloured roofs | low | low | low: noisy over cliffs | n/a |
| emissive | mixed: real lamps and lit windows are found (construction yard's lamp row), but large saturated areas are also flagged: house colour red, magenta palette ranges on civilian roofs, red Nod panels | good where it fires (blue Tiberium tree glows, Fona nearly none) | wrong: red and orange clothing is flagged | crystal cliffs: green speckles (plausible); otherwise little | near empty |
| height | not used: duplicates the normal's information and would only drive parallax or shadow softness, neither of which exists in a 1:1 sprite engine | not used | not used | not used | n/a |

Consequences, applied in the bake and the weights:

* Emissive is filtered after the inference (bake only, the review values are untouched): kept
  only where it is a small hot spot (its 7 x 7 mean below 0.35, none above 0.70), never on
  house-colour pixels (the extraction's mask), never on infantry. Strength 0.8 on structures,
  0.6 on objects, 0 on infantry (E1's TC32 sidecar keeps its own emissive mask, untouched).
* Normals: strength 0.60 structures, 0.45 objects, 0.30 infantry; always as a soft-wrapped
  difference from the flat response, clamped to 0.60..1.50 of the light's added share.
* AO 0.50 / 0.40 / 0.20, spec 0.35 / 0.25 / 0.20 (spec only ever adds at most 0.60 of a light).
* Terrain tiles: the baked tile maps do not replace the shader's relief (section 3.2).

## 2. The bake tool and the packs

`modernization/tools/matbake/` (new): `matbake.py` (bake), `ntcompress.py` (Windows' own
compression through ntdll), `matlook.py` (the look values and the light maths, mirrored from the
shader), `preview.py` (the preview sheet), `sheetcrop.py` (review helper). The other session's
files in `tools/graphics` are imported unchanged, never edited.

What is baked: every frame of every SHP under `modernization/graphics/` in

* buildings (all theatre variants such as GAPOWR / GTPOWR, damaged frames, make-up `*MK` art,
  every frame in the file),
* anims named by a building's `*Anim*` key in art.ini (active, production, special, door,
  deploying, idle; not `ExpireAnim`, `TrailerAnim`, `*ZAdjust`),
* infantry (body frames; the shadow half is skipped),
* terrain objects (`.TEM`, `.SNO`; shadow half skipped),
* overlays except Tiberium and veins (walls, bridges, crates, drums).

Not baked: vehicles, aircraft, voxels (real normals; item 6), smudges, particles, Tiberium.
Frames that are a single flat colour (building shadow frames are in the same files) carry no data.

Same inputs as the review sheets: the inference functions with the sheets' exact parameters on the
same image (buildings, anims, overlays: the frame cropped to its opaque box, normals strength 3.0,
dome 0.40, luminance 0.60, upright bias 0.25; terrain objects: cropped, strength 3.0, upright
0.20; infantry: the whole canvas, strength 3.5, upright 0.25, house mask), then pasted back into
the frame's rectangle. So the per-pixel values are the reviewed ones, before the two filters of
section 1.

Texel (4 bytes, exactly the G-buffer layout of section 3, so a sprite's G-buffer value is a copy):
`R` normal x, `G` normal y (screen tangent space, `128 + 127 n`), `B` AO (high nibble, 0..15) |
spec (low nibble), `A` material id (top 3 bits) | emissive (low 5 bits, 0..31). Transparent
pixels are 0 (no data). Material ids: 1 ground, 2 structure, 3 infantry, 4 object, 5 vehicle
(reserved, never written).

File format `MATP` version 1 (little endian), one file per group:

    header  "MATP", u32 version, u32 entry count, u32 index offset
    blocks  one per SHP: per frame i16 x, i16 y, u16 w, u16 h (0 x 0 = no data), w x h texels;
            compressed whole with ntdll (codec 4 XPRESS_HUFF; 2 LZNT1 and 0 stored also accepted)
    index   56 bytes per entry: name[32] (upper case, e.g. GTPOWR.SHP, TREE01.TEM), offset,
            packed size, raw size, canvas w, canvas h, frame count, category, codec, flags

Keyed the way the TC32 registry keys its sidecars: the file name the game retrieves from its
mixfiles, plus the frame number at draw time. Location: `C:\Westwood\SUN\MatMaps\*.MATP` beside
Game.exe (then `MatMaps\` under the working directory), next to where the TC32 sidecars live.
Missing folder, pack, entry or frame, a damaged block, an unknown codec, or art whose canvas or
frame count differs (a mod): no material data, never an error.

Full bake, run 2026-11-15 on the user's PC (31 worker processes): 676 SHPs, 23,331 frames, about
6 seconds:

| pack | SHPs | frames with data | raw | on disk |
|---|---|---|---|---|
| STRUCT.MATP (buildings + their anims) | 448 | 4,330 | 42.5 MB | 9.9 MB |
| INFANTRY.MATP | 21 | 5,493 | 6.8 MB | 2.2 MB |
| OBJECTS.MATP (terrain objects, overlays) | 207 | 381 | 4.2 MB | 1.1 MB |
| total | 676 | 10,204 | 53.5 MB | 13.2 MB |

Every pack was read back and decoded (`--verify`). A subset run (`--limit 4 --tiles --tile-limit
3`) was made first into `tools/matbake/out_subset`. Tiles: `--tiles` bakes TMP sets per tile
cell into `TILES.MATT` (not loaded by the engine, see 3.2).

Re-bake after the other session regenerates its maps: `python matbake.py --verify` (all), or
`--only buildings` and so on; the engine picks the packs up at the next start.

## 3. The partial G-buffer, ground first

### 3.1 Target and layout

One RGBA8 target the size of the world target (`gputerrain.cpp _RtWorldGeom`), the second colour
attachment of a three-attachment framebuffer `_FbWorldGeom` = {world colour, G-buffer, world
depth} that shares the colour and depth with the existing `_FbWorld` (it does not own them; it is
destroyed first). Cleared to 0 with the world clear (0 = no data). Only the terrain pass is drawn
into `_FbWorldGeom`; every other pass still uses `_FbWorld`, so no program that does not write a
second output is ever bound to it (in Direct3D an unwritten output is not guaranteed to leave the
target alone, so this is avoided rather than relied on). If the target cannot be made, the terrain
draws into `_FbWorld` as before and the light pass sees no data.

| channel | ground (material 1) | sprites (2 structure, 3 infantry, 4 object) |
|---|---|---|
| R, G | normal x (screen right), y (toward the viewer), `128 + 127 n` | baked normal x (right), y (up), same encoding |
| B | the terrain depth key's low byte | AO high nibble, spec low nibble |
| A | 1 x 32 | id x 32 + emissive (0..31) |

The assessment proposed (normal x, y, material | flags, emissive | house bit). Changed: the house
bit was dropped (the baked maps already exclude house colour), AO and spec took the third byte
for sprites, and on the ground the third byte is a check value (3.3).

The terrain's write mask must include alpha now (it is shared by both attachments). The colour
target's alpha then receives the terrain shader's `out_a`, which is 0 (the clear value) except
where the water or wet pavement marks it, exactly as when alpha was not written. [V]

### 3.2 What the terrain writes (fs_gputerrain.sc)

* Ramp: the tile's ramp type (`IsoTileRecord::RampType`, 0..20) rides in the instance flags
  (`4 x ramp` above the depth and extra-image bits). The shader takes the four corner heights of
  that ramp type from `u_ramp` (the game's own table, smartdeform.cpp `_ramp_corners`, copied to
  `GpuMaterialLook::RAMP_CORNERS`; corner order checked against ramp.hh: RAMP_WEST raises the two
  eastern corners), interpolates them bilinearly over the cell (the fraction of the per-pixel map
  position the vertex shader already produces), and turns the gradient into ground axes: one
  level over one cell = 104 / 256. Double ramps 17..20 count as flat, as the game's height and
  tilt tables do.
* Relief: on the classified ground tiles that already get relief shading, the same luminance
  slope (relative to the local mean, screen y halved on the ground) is added as a height
  gradient times `GROUND_RELIEF` (0.35) times the class's relief strength and the diamond-edge
  fade. Luminance is treated as height, as `infer_normals.py` does.
* Normal = normalize(-gradient, 1). Water and extra images (cliff faces, upright parts): no data.
* Every diamond now carries its cell in the surface code (kind 0 = no surface treatment, as
  before), so per-cell fields can be read on every tile.

Decision on tiles: the baked tile maps do not replace the shader's derivation. Reasons: (1) the
inference's dome turns every 48 x 24 diamond into a pillow, i.e. a bevel at every tile border, a
visible grid under a raking light; (2) the shader already computes the same luminance slope per
pixel, with the diamond-edge fade that prevents seams; (3) the baked tiles would cost an RGBA8 page
parallel to the tile atlas for no gain. The tool can still bake them (`--tiles`).

### 3.3 What the light pass does with it (fs_worldlight.sc)

* Sampler 6 `s_wlGeom`, uniforms `u_wlMat[6]`. Unit pixels (marked in the world alpha) are
  never read: they keep the per-object light.
* Ground data is trusted only where the world depth still holds the terrain's own key (low byte
  match): anything drawn later that wrote depth (structures, overlays, terrain objects) hides it.
  Sprites that write no depth (smudges, anims, unit shadows) leave the ground normal in place,
  which is right for things lying on the ground.
* Per light with a source point (POINT; DISC from its lamp; POOL from its lamp; not FLARE): the
  direction to the source in ground axes, and the light's weight `w` is multiplied by
  `clamp(1 + GROUND_STRENGTH (wrap(N.L) - wrap(L.z)), GROUND_FLOOR, GROUND_PEAK)`, `wrap(x) =
  clamp((x + 0.5) / 1.5)`. Flat ground has N = (0, 0, 1), so N.L = L.z and the factor is exactly
  1: today's light. A ramp or crack facing the light takes more of it, one facing away less, never
  under 55 %. Low lights (ground lights, headlights) rake hardest.

### 3.4 Pavement relief and cliff faces for night lights (relief-1302, 2026-12-04; run in a bench scene)

Plan `_triage/plan-render-research-1203.md` section 4, stages 1 and 2. Both only change the G-buffer normal, so only
the light pass's added light (lamps, light posts, headlights, tower beams, flashes) changes; the colour the terrain pass
draws, and with it the painted daytime look and the sun shading, is untouched.

* Pavement and paved roads: the tile walk (`gputerrain.cpp`) marks a dry paved diamond of no ground class with kind 36
  (`GpuSurfaceLook::PAVE_DRY_CODE`; the paved test is the wet pavement's: road land that is not a dirt road, or the
  pavement sets). The terrain shader draws kind 36 exactly as kind 0. For kinds 36 and 32 (wet) it takes the same five
  luminance taps as the ground relief (diamond-edge fade and the large-step fade included) and writes the slope as the
  relief gradient at `GpuMaterialLook::PAVE_RELIEF` (`u_matGround[1].z`), times `GROUND_RELIEF` and the Developer
  page's relief scale like every ground class.
* Cliff faces: `Sun_Face_Cover` already placed an extra image's pixel on the sun shadow's fine height map (`s_sunOcc`)
  and decided whether it stands on a face. That part is now `Face_Frame` (down-slope direction in map axes, face share
  0..1), computed once per extra-image pixel for both the sun shadow and the G-buffer. On a face the normal is tilted
  down the slope by `GpuMaterialLook::FACE_TILT` (2: about 63 degrees from the ground) times the face share
  (`u_matGround[1].w`, 0 when the fine map is missing). The fine map is uploaded and bound also while Sun shading is
  off, and `GpuTerrain_Sun_Ground_Changed` keeps it current then. Bridge-head images (kind 35) are no face.
* The light pass is unchanged: `Mat_Factor` turns the normal into a share of each light between `GROUND_FLOOR` 0.55 and
  `GROUND_PEAK` 1.6, so a face turned to a lamp takes up to 1.6 times the light, one turned away down to 0.55.
* Limits: face pixels drawn in a cliff tile's diamond (not its extra image) keep the flat normal; a face turned fully
  away from a lamp still takes 55 percent (the ground floor); pavement relief reads the art's brightness as height, so
  painted road markings count as bumps where they are faint (strong ones fade out as large steps).

## 4. Buildings, infantry and terrain objects

Done:

* Loader (code/gpumaterial.cpp, beside the TC32 glue): the pack indices are read once (first file
  retrieval), each retrieved SHP whose name has an entry and whose canvas and frame count match
  is remembered by its memory address (the TC32 hook in `Tc32_On_Shp_Retrieved` now also calls
  `GpuMaterial_On_Shp_Retrieved`; any extension, so `.TEM` / `.SNO` objects are found). A name
  hash per address catches shape memory reused for another file. Blocks are decoded on first use
  (ntdll `RtlDecompressBufferEx`, found with GetProcAddress) and kept least-recently-used under
  `RESIDENT_BUDGET` = 48 MB (the whole data set is 53.5 MB raw; a map's set is typically a few
  to 15 MB [E]). `GpuMaterial_Find_Frame(shape, frame)` gives the frame's rectangle and texels.
* Light pass: materials 2, 3, 4 are decoded (normal from screen tangent space onto an upright
  sprite facing the viewer: right (1,0,0), up (0,-0.707,0.707), out (0,0.707,0.707)), and each
  light's weight is multiplied by `Mat_Factor`: `clamp(1 + S_n (wrap(N.L) - wrap(V.L)),
  N_FLOOR, N_PEAK) x (1 - S_ao (1 - ao)) + min(S_spec spec (1 + SPEC_WET x wetness) (N.H)^24,
  SPEC_MAX)`. A flat texel (128, 128), AO 15 and spec 0 gives exactly 1. It stacks on the existing
  building side and height factor, which stays.
* The offline preview uses the same maths (`matlook.py`): `tools/matbake/preview/buildings_lit_preview.png`
  (eight buildings: original, normal, AO, emissive, spec, lit from the left without maps (today),
  lit from the left and from the right with maps, night with emissive and a weaker light).

Sprite side (added later on 2026-11-15, after gpusprite.* became free; built, never run):

* View order (bgfxbackend.cpp; every user refers to the names, none to numbers): 0 scene upload,
  1 light, 2 world (terrain), 3 objects (sprites and the effects other modules draw into it),
  4 MATERIAL (new), 5 interface sprites, 6 world show and weather, 7 haze, 8 post, 9 HDR energy,
  10..16 bloom, 17 post overlays, 18 zoom, 19 prescale, 20 present. Everything from 4 up moved by
  one.
* Material page (gpusprite.cpp): an RGBA8 texture the size of the 8-bit atlas (4096 x 4096,
  64 MB of video memory), made at start-up only when packs exist. Whenever pixels are placed in
  the atlas (`Place_Pixels`), the same place on the material page gets the frame's baked texels
  (found by `Ensure_Frame` through `GpuMaterial_Find_Frame`, used only when the pack's frame
  rectangle equals the SHP frame's) or zeros, so a reused place never keeps another image's
  material. Z-shape reads (raw) carry none.
* Material view (view 4): framebuffer {G-buffer, world depth} (`gputerrain.cpp _FbMaterial`).
  The world batches of the object view are drawn again with the same program and
  `u_spriteMat.x = 1`, state RGB + A write, depth test EQUAL, no depth write, no blend. In that
  mode fs_gpusprite.sc discards overlays, TC32, voxel, translucent, darkening and effect-tagged
  records (so the swaying trees' depth-only fragments write nothing) and every pixel whose baked
  texel is not a structure (2) or object (4); the rest write their texel. The depth is computed
  by the same function the colour pass uses (`Sprite_Depth`), so EQUAL holds exactly where that
  record's pixel is the visible surface. Light frames in true colour only; nothing runs without
  packs. No other program is drawn in that view.
* What ships (conservative, from the assessment): structures and objects: normals and AO with
  the weights of section 7; spec only as the rain sheen (its strength times the surface wetness:
  zero when dry); infantry: nothing (the material pass discards them; they also write no depth),
  they keep today's per-object light; emissive: not used in that round (section 13 reads it).
* Emissive: not shipped in that round (stage 2, section 13, ships it). Holding lamp pixels bright at night needs the building's power level and
  lamp visibility per draw record, and the detected lamp flares (structlights.cpp) already light
  the same lamps; a second, unreconciled source would double them. The bake keeps the emissive
  value in the texel's low 5 bits for a later round.
* Cost [E]: the material view redraws the world batches with a shader that exits early (after
  the record data, the atlas index and one material fetch) for every pixel that is not a
  structure or object with data: about 0.1 to 0.3 ms at 4K in a dense base; the page upload is a
  second texture update per newly placed image (once per image).

Guarantee that an unlit, dry, daytime sprite stays pixel-identical :
the light pass only scales a light's added weight (no light, no change); the emissive hold is zero
by day; the G-buffer write does not touch the colour attachment.

## 5. Ambient darkening and coloured spill

### 5.1 Ambient darkening (gputerrain.cpp `Ao_Update_Field`, fs_gputerrain.sc)

* Input: the light pass's occluder heights (one value per map cell: ground height, 0 under
  shroud, plus every structure the player is shown standing on its foundation; walls 120). Fix
  made here: structures that are VISUAL_HIDDEN (an enemy one inside a stealth field, an invisible
  type) are now left out of that map, as the draw leaves them out; before, their light shadows
  could already outline them (tactical.cpp `Gpu_Light_Update_Occluders`).
* Per cell, along four axes (two map axes and two diagonals) and out to 3 cells: the concavity
  `(h[c + r d] + h[c - r d] - 2 h[c]) / (2 r |d|)`, its largest value over r, over `AO_RISE`
  (0.40) counting full; the mean of the four axes; then a 3 x 3 blur. A planar ramp gives 0, so
  slopes do not darken; the foot of a cliff, the ground beside a wall or between buildings does.
  Recomputed only around cells whose occluder value changed (the map is compared row by row with
  a copy), uploaded as an R8 512 x 512 texture (sub-rectangle).
* Applied in the terrain shader, before wet pavement and water layers: `rgb *= 1 - AO_MAX x
  smoothstep(0, AO_HI, ao)`, AO_MAX = 10 %, AO_HI = 0.65. One level of cliff gives about 4 to 5 %
  at its foot, the ground between two buildings the full 10 % [E from the formula]. Ground only:
  never water, never extra images, never sprites (units, infantry, structures keep their colour).
  It multiplies the map's own lit colour (the ambient term); GPU lights are added later. Shroud:
  nothing under shroud has height, and the shroud covers its own pixels; fog: fogged structures
  are not in the map, so nothing hidden is outlined.

### 5.2 Coloured spill (tactical.cpp)

Wide, weak POINT lights added to the WORLD list after the objects are drawn (the moment the
Tiberium lights are added), so the per-object light of units never includes them, and unit pixels
are skipped by the light pass: units' readability and vehicles' look are unchanged. No shadows
traced for them (cheap), no flicker, no random numbers. At most `SPILL_MAX` (96) a frame.

* Tiberium: every 3 x 3 cell patch at least 35 % full also throws a light of its species colour,
  0.45 of the patch's own light, reach 4.5 cells (the existing light reaches 2 cells and lights
  objects only).
* Fires: every vehicle or structure at or below the red health condition (as the combat effects
  layer's heat shimmer picks burning things), orange (1, 0.55, 0.20), 0.16 x (0.35 + 0.65 night),
  reach 2.5 cells (structures 3.5).
* Firestorm wall posts while the defence is up: blue (0.30, 0.55, 1.0), 0.16 x the same night
  ramp, reach 3 cells.
* Only what the player is shown: not cloaked, not VISUAL_HIDDEN, centre neither shrouded nor
  fogged. Grades: these are WORLD lights, so the weather grade, clouds and dust shade them as all
  steady lights.

## 6. Vehicles

Left entirely alone. Nothing in the voxel path, the per-object light, the direction-aware gain,
the voxel page or the compute passes was changed, and vehicle pixels are marked units that the
light pass never reads material for. The spill lights are added after the objects, so they do not
reach the per-object light either. When the sprite pass writes the G-buffer (section 4), vehicle
records will write 0 (no data). Writing the voxels' real normals and depth (gpu_voxels.md step 3)
is the next step once the user has approved the offline demo; it could not be guaranteed
"unchanged" in this run because depth for unit records changes what the light pass and the
hidden-object outline see.

Update (end of this run): the user approved option C of the offline vehicle demo
(tools/voxeldemo/README.md: falloff, direction and the 0.55..1.75 directional term per pixel from
each pixel's own position and voxel normal, one global gain gC = 1.288, no spec, no AO). It was
NOT started in this run: nothing in the vehicle path changed. What it needs, in order: (1) a
per-pixel position for vehicle pixels (gpu_voxels.md step 3: the winning voxel's view depth as a
second compute output, written as depth or as a height in the G-buffer by the voxel sprite
records), with the CPU fallback path producing the same values or being retired for lit frames;
(2) the voxel records writing their normal into the G-buffer (needs the material view of
section 4, since the object view is shared); (3) the light pass evaluating each light per pixel
on those pixels with the directional term and gC in place of the per-object gain, and the sprite
shader's per-object gain switched off for exactly those pixels, so an unlit vehicle stays the
same pixel.

Done (2026-11-15, vox-depth then vox-lighting-c; built, not run): step 1 is gpu_voxels.md
section 10; steps 2 and 3 are gpu_lighting.md section 18. Material id 5 is now written: by GPU
voxel records with per-pixel depth that are lit per object, in batches of their own, as (normal
code 0..225, lift high byte, lift low byte, 5 x 32). The material view also runs without packs
when such records exist (then only they are drawn into it). The light pass reads material 5
only on pixels whose world alpha is `GpuLightLook::VOX_MARK`; the ground and sprite material
code of sections 3 and 4 never sees it.

## 7. Values (code/gpumaterial.h `GpuMaterialLook`)

| value | | meaning |
|---|---|---|
| WRAP | 0.5 | soft wrap of N.L |
| N_GAIN | 1.0 | gain on the difference from the flat response |
| N_FLOOR / N_PEAK | 0.60 / 1.50 | least / most share of a light's added weight on sprites |
| SPEC_POW / SPEC_MAX | 24 / 0.60 | highlight sharpness, most added weight from it |
| SPEC_WET | 1.0 | highlight gain added at full surface wetness |
| STRUCTURE | 0.60, 0.50, 0.35, 0.80 | normal, AO, spec, emissive strength |
| INFANTRY | 0.30, 0.20, 0.20, 0.00 | |
| OBJECT | 0.45, 0.40, 0.25, 0.60 | |
| GROUND_STRENGTH | 0.80 | ground normal strength |
| GROUND_RELIEF | 0.35 | relief slope to normal tilt |
| GROUND_FLOOR / GROUND_PEAK | 0.55 / 1.60 | |
| LEVEL_PER_CELL | 104 / 256 | one level over one cell |
| EM_NIGHT_ON / EM_NIGHT_FULL | 0.15 / 0.60 | night levels where emissive starts / is full (sprite pass, pending) |
| AO_STEPS / AO_RISE / AO_HI / AO_MAX | 3 cells / 0.40 / 0.65 / 10 % | ambient darkening |
| SPILL_TIB_REACH / SHARE / FILL | 4.5 cells / 0.45 / 0.35 | Tiberium spill |
| SPILL_BURN_REACH / SPILL_BURN / RGB | 2.5 cells (x1.4 structures) / 0.16 / (1, 0.55, 0.20) | fires |
| SPILL_FIRESTORM_REACH / SPILL_FIRESTORM / RGB | 3 cells / 0.16 / (0.30, 0.55, 1.0) | Firestorm walls |
| SPILL_MAX | 96 | spill lights a frame |
| RESIDENT_BUDGET | 48 MB | decoded material data kept in memory |
| RAMP_CORNERS | 21 x 4 | corner heights per ramp type (smartdeform.cpp) |

Bake-only values (matbake.py): emissive spot filter 0.35 / 0.70 (7 x 7 mean), the review
parameters of section 2.

## 8. Identity guarantees

* No light on a pixel: the light pass is not drawn there (no tile) or adds `1 - prod(1 - a)`
  with every `a` scaled by the factors above; with no light every `a` is 0. The material factors
  never touch a pixel no light reaches. [V]
* Flat ground with a light: N = (0, 0, 1) encodes to (128, 128), decodes to exactly 0, 0, 1, the
  factor is exactly 1. [V maths]
* Water, extra images, unit pixels, pixels a later sprite wrote depth over: no ground data, factor
  1. [V]
* Changed without any light: ground in concave places (5.1, at most 10 % darker). That is the
  ambient darkening the user asked for; every object (structures, units, infantry, trees) keeps
  its colour.
* Changed with lights: lit slopes, cracks and stones of the ground (3.3); spill lights add light
  on ground and structures (5.2). Buildings, infantry and objects: unchanged until section 4's
  sprite part is done.
* The interface: the G-buffer is written by the terrain pass only and read by the light pass
  only; the spill lights are WORLD lights, drawn before the grade, the shroud and every interface
  layer, as all steady lights (gpu_lighting.md 4, 10.5). The terrain darkening is inside the
  terrain pass. No interface draw reads or writes anything new. [V by reading the existing order;
  bgfxbackend.cpp was not changed]

## 9. Memory and cost [E unless marked]

* G-buffer: RGBA8 at the world target's size: 3840 x ~2000 x 4 = about 31 MB (33 MB at full
  2160). [V format]
* Ambient field: 256 KB on the GPU; on the CPU 512 KB copy of the occluder map, 1 MB raw values,
  256 KB field.
* Material packs: 13.2 MB on disk; indices about 40 KB in memory; decoded data at most 48 MB,
  typically 5 to 15 MB for one map's art; decode cost a few ms per SHP, once, at its first draw
  (only once item 4's sprite part reads it).
* Terrain pass: one more 4-byte write per ground pixel (about 31 MB a frame of bandwidth), a few
  ALU for the ramp normal, one bilinear fetch for the darkening: 0.05 to 0.15 ms at 4K.
* Ambient field, CPU: a 512 KB row compare a frame (about 0.02 to 0.05 ms) plus recompute around
  changes (a building placed: a few hundred cells, microseconds); the first full field of a map
  is about 6 M lookups, 10 to 20 ms once.
* Light pass: one more fetch per lit pixel and about 20 ALU per light reaching a pixel with
  material data: 0.05 to 0.15 ms in a lit night base.
* Spill lights: up to 96 more unshadowed lights, each covering 10 to 30 tiles of 64 x 64 px:
  0.1 to 0.3 ms with many fires and fields in view; nothing when none is in view.
* Total added in a busy night base: about 0.3 to 0.6 ms; with no light in view: the G-buffer
  write and the darkening fetch only (about 0.1 ms).

## 10. Limits

* The maps are inferences; strengths are low on purpose and the look can only be judged on screen.
* Ground relief uses luminance as height, as the inference does; on art whose bright pixels are
  painted sunlit faces rather than raised ones, the relief response to a light is a guess.
* The ground check uses 8 bits of the depth key: a sprite whose depth key differs from the ground
  by a multiple of 256 rows would wrongly take the ground normal (rows of 256 px apart: rare).
* The ambient field is per cell (bilinear): no darkening finer than about half a cell.
* Spill lights from fires are steady (no flicker) and do not cast shadows.
* Building animations are found from art.ini keys of the stock and dumped INIs; an anim named
  only in a mod's art is not baked.
* Shape memory reuse is caught by name hash and canvas / frame count checks; art with the same
  name, canvas and frame count but different pixels (a mod) would take the stock maps.

## 11. Files

New: code/gpumaterial.h, code/gpumaterial.cpp; modernization/tools/matbake/ (matbake.py,
ntcompress.py, matlook.py, preview.py, sheetcrop.py, preview/buildings_lit_preview.png,
review/ crops); C:\Westwood\SUN\MatMaps\STRUCT.MATP, INFANTRY.MATP, OBJECTS.MATP,
bake_report.json; this document.
Changed: code/gputerrain.cpp, code/gputerrain.h, code/shaders/fs_gputerrain.sc (G-buffer
target and output, ramp flags, cell code on every diamond, ambient field), code/gpulight.cpp,
code/shaders/fs_worldlight.sc (G-buffer read, material factor), code/tactical.cpp (spill
lights, hidden structures out of the occluder map), code/tc_engine_glue.cpp (one call to the
material hook). Later the same day: code/gpusprite.cpp/.h, code/shaders/fs_gpusprite.sc (material page and pass), code/bgfxbackend.cpp (VIEW_MATERIAL, views renumbered), code/gpumaterial.* (GpuMaterial_Available). Not touched: the voxel path.


## 12. Stage 1 of the full light-map work (2026-11-15, night; built, not run)

The user asked "Are the lightmaps in use currently?" and, given the list of unused parts, answered
"Lightmaps: All including infantry". This stage does the coverage and small items; emissive windows
and lamps at night and any daylight response are later stages. The audit is
`docs/_triage/lightmap-status.md`. Presentation only: no simulation, save or network change; no
option, INI key or options row (the maps are on whenever the packs are present, as before).

### 12.1 Log line and counters

* `[GPUMATERIAL]` (gpumaterial.cpp `Log_Load`), once when the packs are indexed: packs loaded and
  failed, entries per art class (structure, infantry, object, unit, smudge), packed kilobytes, raw
  megabytes, the decode budget, the folders tried, and for each pack that failed why (cannot be
  opened, bad header or index). With nothing loaded the line says the maps are off and what was
  tried. A matching SHP name whose canvas or frame count differs gets its own line (the first
  eight).
* `[GPUMATERIAL] material view ...` (gpusprite.cpp): once when the material view starts running and
  when it cannot (no view set up, no page and no packs, no uniform, parity colour mode, no
  framebuffer). Menus and compare frames are not logged. At most eight lines a session.
* `[GPUSPRITE_STATS]` (every 256 drawn frames) now also gives, per frame, the records drawn with
  maps per class and the records drawn without (voxels, TC32 frames and everything unbaked), the
  frames the material view and the decal sub-pass ran, SHPs decoded, resident kilobytes, and the
  retrieved SHPs that matched or mismatched an entry. `AtlasEntry::Mat` carries the material id of the
  maps placed with an image, so the count costs one array increment per record.

### 12.2 Swaying trees keep their maps

The material pass discarded every effect-tagged record. It now discards effect kinds 2 to 6 only
(waterfall, vein, veinhole, floater, fiend) and lets kind 1 (foliage) through. The shader already
read the texel at `sloc`, the position the foliage shear displaces the image to, and the colour pass
reads the colour at the same `sloc` with the same wind uniforms, so the map follows the sway. The
depth is the record's own, as before, so the equal test holds exactly where the colour pass drew the
tree. Footprint pixels (no colour at the displaced position) still write nothing.

### 12.3 Infantry and SHP units

Both are lit per object (the lights at the unit's position as one gain on its colour, with the main
direction vehicles already use), and the light pass never reads them (their pixels are marked). So
they are shaped in the sprite pass, not through the G-buffer:

* `Emit_Record` hands the light direction to records of 8-bit images that carry infantry or unit
  maps (the same free parameter slots the voxel images use). The colour pass reads the pixel's baked
  texel from the material page (bound only in true-colour light frames) and scales the gain by
  `clamp(1 + S_n x share x (wrap(N.L) - wrap(Flat.L)), 0.60, 1.50) x (1 - S_ao x share x (1 - ao))`.
  N is the baked normal in the view's screen frame, which is the frame the light direction is in;
  share is how much of the light comes from the main direction (lights from opposite sides cancel to
  none). A flat texel with full AO, zero gain or no main direction changes nothing.
* Strengths: infantry normal 0.30, AO 0.20 (`GpuMaterialLook::INFANTRY`); SHP units 0.40 and 0.25
  (`UNIT`). No spec and no emissive for either.
* Cost, per frame [E]: no new records and no new draw submissions (infantry already draw in the
  object view). One extra point-sampled fetch per lit infantry or unit pixel: hundreds of infantry
  at about 150 pixels each is under 0.01 ms. The material pass now skips the batches of lit-per-object
  records (infantry, units, aircraft), which it rasterised and discarded before, so it got cheaper.
* E1 (the one infantry type drawn from a TC32 sidecar in true colour) takes the same shading: its
  record also places the plain 8-bit frame in the atlas, so the baked maps of E1.SHP are on the
  material page, and passes that place and the offset of the TC32 crop inside it (texels 5 and 6 of
  the record, free for TC32). The TC32 art is assumed to match the 8-bit frame's pixels, since the
  baked maps come from the 8-bit art; where the sidecar differs, the shading is off by those pixels.
  Pixels outside the 8-bit frame's rectangle get none.
* Atlas and memory: nothing extra for 8-bit infantry: their maps were already uploaded to the
  material page beside each placed frame (the page is the atlas's size). INFANTRY.MATP decodes
  lazily per SHP. E1 costs its drawn 8-bit frames in the atlas (292 frames of about 15 x 25 px at
  most, about 0.1 MB, 0.5 MB with the material page, only the frames that are drawn).

### 12.4 New art classes (matbake.py)

`matbake.py --only units,smudges,tiberium` wrote three packs of their own, so the three packs the
user approved are untouched (a bake of GTPOWR, GAPOWR, GADEPT, NAWEAP, E1 and TREE01 with the
current tool equals the old packs frame for frame). A backup of the old state is at
`C:\Westwood\SUN\MatMaps_backup_before_stage1`. `bake_report.json` keeps the old entries and adds
the new. One fix in the tool: `infer_light_maps.py` gained a 2x Lanczos prepass after the first bake,
which would change every value and break the shapes, so `matbake.py` now passes `lanczos_factor=1`.

| pack | what | material id | notes |
|---|---|---|---|
| UNITS.MATP | the 14 SHP units (visceroids, floater, others), body frames | 6 | like buildings (silhouette dome plus luminance), house colour excluded, emissive zero |
| SMUDGE.MATP | 47 craters and scorch marks, both theatres | 7 | luminance as height only (no dome: a crater is a dent), normal converted to ground axes, no spec, emissive zero |
| TIBERIUM.MATP | TIB01-20 and BTIB01-03, both theatres (42 SHPs) | 4 | as overlays, emissive zero |

Why Tiberium: crystals stood flat in the G-buffer, so a headlight, lamp, flash or lightning on a field
lit every crystal pixel the same. The map makes them take that light by facet and by AO, and does
nothing unlit. The field's own Tiberium lights are objects-only lights (no weight below 30 leptons
above the patch, fs_worldlight.sc), so they barely reach the crystals and the maps do not change the
field's own glow. The haze and the spill light are separate and unchanged. Emissive is zeroed so a
later night pass cannot add a second glow. (Review correction: the first text said the Tiberium
lights exist to light the crystals.)
Why not veins and veinhole: the effect shader moves, scales and fades them every frame, so a baked
normal would not follow, and flat ground decals gain nothing from facets.

Coverage (SHPs with maps / extracted, by name): before 734 of 1,446, after 838. Per class: Tiberium
0 to 42 of 42, SHP units 0 to 14 of 14, smudges 0 to 47 of 47, everything else unchanged. Not baked:
veins and veinhole (4), particles (7), and 450 interface, cursor and unlisted pieces (59 of those
already shared a name with a baked entry). Pack entries: 674 distinct names before, 777 after.

### 12.5 Smudges

A smudge is drawn with `SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ALPHA` only (smudtype.cpp): no depth
test and no depth write (record depth mode 0), right after its cell's tile, so whatever is drawn
later covers it. Its record carries no depth parameters, so the material pass's equal test cannot be
used. A batch that holds a baked smudge is marked (`SpriteBatch::HasDecal`) and drawn first in the
material view, untested, with only R, G and A written (`u_spriteMat.y = 1`): the ground-axes
normal in R, G, id 7 in A's top bits and the AO nibble in A's low bits. B keeps the terrain's
depth-key byte, so the light pass takes a decal texel only where the world depth still holds the
terrain's key (the same test plain ground uses): where a sprite wrote depth over the smudge the
texel is ignored, and the structure and object material written after it with the equal test
overwrites it. Frames with no baked smudge in view run nothing extra, and the equal-test pass now
skips every depth-mode-0 batch (it has no depth to match), so a smudge batch is still submitted only
once. The light pass reads id 7 as
ground (`mat_id` 1, so the light tower cone still treats it as terrain) with the baked normal, the
AO, and its own strengths (normal 0.70, AO 0.30, `SMUDGE`). (Review correction 2026-11-15: the first
version assumed a LESS test and set `HasDecal` only for depth mode 1, which no smudge has, so the
smudge maps were never drawn.) Where a decal is drawn it
replaces the ground relief normal of the cell under it (the ramp tilt is not combined), so on a
slope a crater's response is that of a flat dent; on flat ground it is the intended one.

### 12.6 Dry-weather shine

The spec channel was scaled by the surface wetness, so it was zero when dry. The strength is now
`strength x (SPEC_WET x wet + SPEC_DRY x (1 - wet))` (gpulight.cpp `spec_gain`), with
`GpuMaterialLook::SPEC_DRY` = 0.15, so a dry roof gets 15 % of the rain highlight and rain still
reaches the old value. The highlight sits inside each light's added weight, so it appears only where
a lamp, flash or lightning light reaches the pixel, is capped at +0.60 of that light, and is zero
with no light. SPEC_DRY = 0 restores the old behaviour; it is the one constant to tune.

### 12.7 Values and files

New in `GpuMaterialLook`: `MAT_UNIT` 6, `MAT_SMUDGE` 7, `SPEC_DRY` 0.15, `UNIT` { 0.40, 0.25, 0, 0 },
`SMUDGE` { 0.70, 0.30, 0, 0 }. Uniforms: `u_spriteUnit[3]` (sprite shader: infantry and unit
strengths with the clamp, the wrap and an on flag), `u_wlMat[2].zw` (smudge AO and normal strengths).

Memory: 1.9 MB more on disk (UNITS 1.6, TIBERIUM 0.2, SMUDGE 0.07), 7.5 MB more raw (61 MB in all
against the 48 MB decode budget, which holds only what a map uses and drops the least recently
used SHP first). No new GPU memory. Cost [E, nothing measured]: infantry and units above; Tiberium
adds records to the material pass that it already redraws (a fetch each, then write); the decal
sub-pass only in frames with a smudge in view; the light pass does the same fetch it did, with a
few more ALU on Tiberium and smudge pixels under a light.

Changed files: code/gpumaterial.h and .cpp (ids, constants, log, statistics), code/gpusprite.cpp
(atlas entry material id, record counters, stats line, material view log, unit uniform and
binding, the material pass skips lit-per-object batches and draws the decal sub-pass),
code/shaders/fs_gpusprite.sc (foliage, decal mode, unit shading), code/gpulight.cpp (spec gain,
smudge strengths), code/shaders/fs_worldlight.sc (id 7), modernization/tools/matbake/matbake.py and
matlook.py.

### 12.8 Limits

* The maps are inferences; infantry maps at 10 to 15 px are weak by nature, so their strengths are
  low and the result is a mild shading. Nothing was seen on screen.
* Units and infantry are shaped by the lights' one main direction at the unit, not per light; a unit
  between two lights from opposite sides gets no shaping (share near zero).
* The dry shine also applies to spill lights (Tiberium, fires); the small gain and the cap keep it
  minor. White walls and snow-coloured roofs shine a little, because the spec map is brightness.
* Smudges: the decal replaces the ground ramp normal under it; a smudge drawn across a cliff edge or
  under translucent art gets no special handling.
* Swaying trees: the displaced texel is read exactly as the colour is, so the map has the same
  one-pixel shifts the colour has.
* The UNITS, SMUDGE and TIBERIUM packs are keyed by file name, canvas and frame count like the rest;
  a mod's art with other sizes simply gets no maps (logged for the first eight).


## 13. Stage 2: glowing windows, lamps and signs on buildings (2026-11-15, night; built, not run)

Presentation only. The emissive channel (A, low 5 bits) of STRUCT.MATP is now read by the sprite pass.
Option: Video options, QUALITY group, row "Building lights at night" (`[Video] BuildingNightLights`,
default yes, GPU world view only, `Options.BuildingNightLights`). Off, nothing of this section runs.

### 13.1 The bake rule was too loose and is fixed

The first emissive bake flagged 725,664 of 5,075,723 opaque structure pixels (14.3 %). A contact sheet of 30
buildings (GDI, Nod, civilian; `modernization/exports/emissive_masks/contact_sheet_30_buildings.png`, art on
the left, flagged pixels in magenta on the right) and of the cases that looked wrong
(`contact_sheet_ruins_fences_anims.png`) showed: window rows on the city buildings were found well, but
saturated paint was flagged as light (the orange walls of the abandoned buildings ABAN02 and ABAN03 about 20 %,
yellow and green panels of CT0009, the red stripes of the Nod fence, billboard frames), and ruins, wrecks,
make-up (construction) frames and fences cannot glow at all. The military buildings carry almost no real lamps in
their art (0 to 0.6 % flagged on frame 0), which is right.

`matbake.py` now applies a second rule to buildings and building animations (`emissive_stage2`, constants
`EM_*`): ruins, wrecks, make-up frames, fences and walls (`ABAN*`, `CACRSH*`, `CTCRSH*`, `*MK`, `*FNCE*`,
`*WALL*`) get zero; a frame of more than 400 opaque pixels scales each pixel's emissive value by how far its
luminance stands above its neighbourhood (0.06 to 0.20 over a weighted local mean) and keeps at most 5 % of the
frame's pixels (the strongest); a frame of 400 pixels or fewer is a lamp sprite (blinking lights) and is left
as it was. Only the emissive bits changed (checked on every frame: normal, AO, spec and material id equal the
old pack). Result of that rule: 150,193 flagged pixels (2.96 %).

Review fix (same day): the building animations were extracted with ANIM.PAL, but the game draws every building
animation with ShouldUseCellDrawer (all but FSIDLE and NAREFN_B) through the building's house drawer: the unit
palette, house colour at indices 16 to 31 (building.cpp sets `AlternativeDrawer`). The two palettes differ at
almost every index, so the emissive of the animations was guessed from colours the game never shows, and 18,924
flagged animation pixels were house colour (the NAAPWR, NAPOWR, GAPILE and NAOBEL animations almost entirely).
`matbake.py` now maps each animation pixel back to its ANIM.PAL index, infers the emissive from the frame
recoloured to UNITTEM.PAL and zeroes indices 16 to 31 (`anim_as_unit_palette`, `own_palette_anims`). Normal, AO
and spec of the animations keep their earlier values (they were also inferred from the ANIM.PAL colours; not
changed here). Result: 55,936 flagged pixels (1.10 % of 5,075,723); only animation entries changed, and only their
emissive bits. Review sheet: `modernization/exports/emissive_masks/anims_unit_palette_review.png` (ANIM.PAL art,
unit palette art, old and new flags).

The pack before stage 2 is `C:\Westwood\SUN\MatMaps_backup_before_emissive\STRUCT.MATP`, the first stage 2 pack
`STRUCT_stage2_first_rule.MATP` beside it. Rebake: `py matbake.py --only buildings,anims` (both groups: they share
STRUCT.MATP, and a run with only one of them writes a pack without the other).

### 13.2 What a glowing pixel does (fs_gpusprite.sc, colour pass)

For an opaque 8-bit structure record that carries a glow level (parameter texel 6 z, free for those records),
the pixel's baked emissive value `em` (0..1) is read from the material page. Its unlit colour is the colour
table's own row (`u_spriteLut.y`, the translator's neutral row, house remap included). With `lost` = the share of
that brightness the cell's light took away (`1 - sum(colour) / sum(unlit)`):

    dark   = max(scene darkness, smoothstep(EM_LOCAL_LO, EM_LOCAL_FULL, lost))
    glow   = em x STRUCTURE[3] (0.80) x building level x dark
    colour = mix(colour, max(colour, unlit), glow) x (1 + EM_LIFT x glow)

So a window keeps the art colour instead of the night colour, and shines 12 % brighter at full glow. A lit cell
(`lost` 0) or a pixel with no emissive value changes nothing. By day the scene darkness is 0, but where a dark map
or a shaded corner takes more than 12 % of the unlit brightness the glow follows that too ("low light"). So on a
day map whose ambient keeps cells well below the unlit row (about 0.85 or less) window pixels are already held
part of the way toward their own art colour by day (at 25 % lost, about a third of full glow). The pixels move
toward the art's own colours, never past 1.12 of them. On such maps a lamp light falling on a window lowers
`lost` and so the hold: a window can read slightly dimmer under a headlight than beside it. Scene darkness is `smoothstep(EM_NIGHT_ON 0.15, EM_NIGHT_FULL 0.60, max(night
level, 0.9 x storm darkness))`: night, rain, blizzard, dust and ion storms. It is not applied to translucent or
cloaked records, TC32 or voxel images, effect-tagged records (the GDI Tech Center dome keeps its own interior
light) or the interface.

### 13.3 Building level (tactical.cpp `Gpu_Building_Glow_Level`)

0 when: the option is off or the frame has no light pass; the structure is not active, not placed, fogged or in
the shroud (centre test as the lamps use); hidden (VISUAL_HIDDEN) or an invisible type; under construction or
being sold (BSTATE_CONSTRUCTION, MISSION_CONSTRUCTION or MISSION_DECONSTRUCTION); and `Lights_Dark()`: switched
off, stunned (EMP), destroyed, or a power consumer while its house has less than full power. Going dark or coming
back eases over half a second (a render-side map keyed by building, stepped by wall time) with a flicker. Damaged
at yellow health: 0.8 to 1.0 flicker; at red: mostly 0.45 to 1.0 with about a third of the steps near 0.15.
The flicker steps every 3 game frames, as the lamp flicker does. With Reduce flashes on (Accessibility page) it
holds a steady middle level instead (0.9 at yellow, 0.725 at red).
While a cloak fades the level falls with `TranslucencyLevel`. The level is handed to the sprite pass around the
body render (Draw_Objects and Draw_Buildings), the overlays pass (turrets, sandbags) and each building animation
(anim.cpp `Draw_It`, owner's level) by `GpuSprite_Set_Emissive`. Enemy structures follow the same tests as their
sprites; shroud hides the glow because the soft shroud covers it as it covers the sprite.

### 13.4 Halo, and not lighting a lamp twice

The halo path that exists is the lamp flares of structlights.cpp (a core and a halo per lamp found on the art,
drawn by the light pass). The HDR bloom chain takes only the FLASH list's energy, so no new pass was added and
nothing was routed through it. Two changes:

* `Structure_Glow_Lamps` (structlights.cpp) adds up to four extra flares per body frame from the baked emissive
  map: 6 x 6 pixel cells holding at least 2.0 of emissive weight, at the weighted centre, coloured from the art,
  weight at most 0.35 (a faint halo, no streak), skipped when a lamp found by the palette scan, or an earlier
  extra, lies within the merge distance (9 px). GPU world view with the option on only; the classic path keeps
  its own lamps. They are added only while the world light list holds fewer than half its places
  (`GPU_LIGHT_MAX / 2`): the building lamps are gathered before the tower pools, headlights and spill lights,
  and on a 4K view of a city the extra flares (two lights each) could otherwise fill the list before those.
* In the light pass a flare's weight (core, halo and streak) on a pixel with an emissive value is multiplied by
  `1 - EM_FLARE_DAMP (0.55) x scene darkness x emissive`, so a lamp whose pixels the sprite pass already holds
  lit does not get a full flare on top. The flares go out with the structure as before (`Lights_Dark`,
  construction, cloak, shroud), the same conditions that zero the glow. The hand placed glows (the rules light
  source on the ground, the Tech Center spill, light tower pools) are ground lights: not touched, still one
  source each.

### 13.5 Cost and limits

* Sprite pass: one material fetch per opaque structure pixel of a record with a glow level (a record with level 0
  skips it). Light pass: no new fetch (the material texel is already read), one multiply per flare. CPU: one map
  lookup and `Lights_Dark` per building per draw call (three or four), plus a cached cluster scan per body frame.
  No new texture, no new pass. [E, nothing measured]
* The glow lifts to 1.12 x the unlit colour at most, not above white; there is no real bloom.
* Terrain objects, Tiberium and overlays do not glow (only structures and their animations); street lamps are
  not buildings.
* The level is per building, not per window: a damaged building flickers as a whole, and a building seen first
  while dark starts dark.
* Fogged (remembered) structures are drawn by the fog layer and do not glow.
* Nothing was run: every statement about the picture is unverified on screen.

Changed: matbake.py (rule); MatMaps\STRUCT.MATP (rebaked); code/gpumaterial.h (`EM_*`); gpusprite.h/.cpp
(`GpuSprite_Set_Emissive*`, record level in texel 6 z, `u_spriteUnit` four vectors); code/shaders/fs_gpusprite.sc;
code/shaders/fs_worldlight.sc and gpulight.cpp (flare damp in `u_wlMat[3].w`); tactical.cpp and tactical.h
(level, scene, draw brackets, extra lamps); anim.cpp; structlights.h/.cpp; options.h/.cpp; shellsetup.cpp.

## 14. Stage 3: the sun shades the maps in daylight (2026-11-15, night; built, not run)

Presentation only. Until now the maps answered only GPU lights, so with no lamp near a building nothing
changed. A directional sun (a moon at night) now shades every opaque pixel with a baked texel: structures and
their animations, terrain objects, overlays and Tiberium, infantry (E1 through its TC32 frame too), SHP units
and smudges. Voxels keep their own key light, whose direction the sun is. The ground relief turns to the same
direction. Option: Video options, QUALITY group, row "Sun shading" (`[Video] SunShading`, default yes, GPU
world view only, `Options.SunShading`) and `[Video] SunShadingStrength` (default 1.0, 0 to 2, INI only). Off,
nothing of this section runs and the frame is the stage 2 frame.

### 14.1 Direction: the engine's voxel light, which the art agrees with

The sun is one world direction, taken from `_voxel.h` `VoxelLightSource` (`Set_Voxel_Light_Angle` with
`DefaultLightAngle` 45 degrees). That vector is in the voxel view's frame (after `Get_Isometric_View_Matrix`:
x screen right, y up the screen, z toward the viewer; the view is 30 degrees above the ground, the 2:1
dimetric):

| frame | vector |
|---|---|
| view (x right, y up the screen, z toward the viewer) | (-0.707, 0, 0.707) |
| cell axes (X, Y, height) | (-0.067, 0.933, 0.354): almost along cell +Y (screen left and down) |
| ground axes (x right, y toward the viewer, z up) | (-0.707, 0.612, 0.354) |
| elevation | 20.7 degrees |

Measured against the other sources (`modernization/tools/sunshade/measure_light.py`, 215 building body frames,
466,441 pixels, house colour and the outer ring excluded):

* Painted shading. Luminance (over each sprite's mean) regressed on the silhouette dome normal (the half of
  the baked normal that does not come from luminance): `1.457 - 0.354 nx - 0.065 ny - 0.460 nz`. In the
  screen plane the light is (-0.98, -0.18): from the screen's left, with hardly any vertical part. Against the
  baked normal: `1.000 - 0.114 nx - 0.001 ny`, the same direction. Taken one by one, 68 % of the sprites lean
  the same way. The art is not lit from the upper left: the vertical part is zero to slightly from below, as
  the voxel light's is (0).
* Painted shadows. The shadow frame (second half of the frames) lies to the screen's right of its body in
  99 % of 174 frames. Its far end lies (41, -12) px from the foot (median); on the ground the shadow points
  (0.89, -0.46) (x right, y toward the viewer). The voxel light's shadow points (0.76, -0.65): 12 degrees
  apart, same side.
* Voxels. `VoxelShadowLightVector` throws voxel shadows to the screen's right, and the voxel normal table
  lights the side facing (-0.707, 0, 0.707). Same vector, by construction.
* Ground relief. `GpuGroundLook::RELIEF_LIGHT_X/Y` lit the relief from the screen's upper left (toward the
  light (-0.55, -0.83) in ground axes, the back). That disagreed with all of the above on the y side. With
  the sun on, the relief takes the sun's ground direction (-0.756, 0.655) (`GpuTerrainView::Sun`,
  `Ground_Fill_Params`); with it off, the old constants. The relief turns only in frames that run the light
  pass (tactical.cpp `_GpuLights`), as the sprites do, so ground and sprites never disagree (final review fix).

The water's slope shading and sun glints (fs_gputerrain.sc, fixed vectors from the back) are left alone: a
glint needs the light behind the water as the viewer sees it, which a sun on the viewer's side cannot give.

Sprite normal maps are baked in screen space, which is the voxel view's frame, so the dot product is taken
there. This equals turning the normal into world space through the fixed basis: screen right = cell
(0.707, -0.707, 0), screen up = (-0.354, -0.354, 0.866), toward the viewer = (0.612, 0.612, 0.5). Smudge
texels are in ground axes and use the sun's ground vector. The light pass's lamp shading (section 4) still
turns sprite normals with a 45 degree basis; that is unchanged here.

Facing check (`facings_titan.png`, `facings_voxel_box.png`): the Titan's first walk frame at each of its 8
facings is lit on the left (lit texels' mean x 42.6 to 45.7 against darkened 48.4 to 50.5), with its painted
shadow on the right at every facing. A box lit by the voxel table's formula at 8 facings has its brightest
face toward cell +Y (sun.normal 0.79 to 0.91) and its shadow on the far side at every facing.

### 14.2 The ratio (fs_gpusprite.sc `Sun_Ratio`, colour pass)

The art already holds its painted light, so the sun does not light it a second time. Each pixel's colour C
(after the cell light, house colour, weather films and building glow, before the per-object lamp gain) is
multiplied by a ratio around 1:

    n' = the baked normal with SUN_TILT (0.60) of its tilt
    d  = W(n'.L) - W(L.z) - SUN_BIAS        W(x) = clamp((x + 0.5) / 1.5, 0, 1); L.z: a texel facing the viewer
    d  = d x mix(SUN_RIM_KEEP, 1, clamp((n.z - 0.55) / 0.35))       only where d < 0 (the rim turned away)
    r  = clamp(1 + S x SUN_NORMAL[class] x d, 0.82, 1.18)
         x (1 + S x SUN_AO[class] x (ao - SUN_AO_REF) x clamp((n.z - 0.93) / 0.05))
    C' = min(C (1 + (r - 1) rgb), 1)

S is the sun's strength (14.4) and rgb its colour with luma 1. A texel facing the viewer with mean AO gives
r = 1, so flat art and its palette colours are kept; slopes toward the sun go up to 18 % brighter, slopes away
up to 18 % darker. Smudges: d = W(n.L) - W(L.z) with the ground vector, flat being straight up. `SUN_BIAS` and
`SUN_AO_REF` are calibrated so that the mean ratio over the structure texels (every seventh STRUCT entry,
126,057 texels) is 1.000.

Two fixes came from the strips (`sunshade_strips.py`):

* The bake's AO darkens every outline texel (rim mean AO 0.63 to 0.72, inside 0.94 to 0.96). Applied
  everywhere, it drew a dark halo round every building (rim mean ratio 0.94 to 0.95). The AO term now fades
  in over n.z 0.93 to 0.98: rim mean ratio 0.96 to 0.99, inside 0.99 to 1.01.
* The silhouette dome tilts the outline strongly, so the rim turned away from the sun was outlined dark. The
  darkening there keeps 35 % (`SUN_RIM_KEEP`), and only 60 % of the tilt is used.

Voxel images: the voxel's continuous shade v (its key light, the same direction) becomes
`SUN_VOXEL_REF + (v - SUN_VOXEL_REF) x keep x rgb` (`SUN_VOXEL_REF` 0.89, the table's shade for a face
toward the viewer). In neutral daylight keep is 1 and only the colour tint changes (lit faces 3 % warmer,
faces turned away a little cooler). At night and in storms keep falls (14.4), so vehicles lose contrast as
the sprites do. The voxel shading table and the voxel image cache are not touched. The voxel change runs on
every frame the sun is on (`u_spriteSun[8].y`), so the tint does not appear in one step when keep first
falls below 1 at dusk or as a storm builds (review fix; the first version tested keep < 1).

A glowing window or lamp (section 13) takes only `1 - glow` of the ratio's change: it is its own light, so
at night the moon does not shade it (review fix).

Not shaded: translucent and shadow records; waterfall, vein, veinhole and floater effects; the interface;
parity mode; the CPU view. The Tiberian Fiend (DOGGIE, effect kind 6) is shaded since the final review: its
effect only recolours, so the texel at its position is its own.

Whole-pack check (review; all frames of every pack, the shader's formula): mean ratio STRUCT 0.9998, OBJECTS
1.0004, INFANTRY 0.995, UNITS 0.997, SMUDGE 0.997, TIBERIUM 0.988; least 0.811, most 1.134; 2.1 % of
structure texels below 0.90 and 0.4 % above 1.10. Pieces that tile have a seam in the ratio where one
piece's right rim meets the next one's left rim: low bridge pieces 1.012 on the left fifth against 0.991 on
the right, wall segments about 1.02 to 1.05 against 0.94 to 0.98. In side-by-side strips at the art's own
contrast neither shows; it has to be judged on screen.

### 14.3 Measured on the art (evidence/sunshade/stats.txt)

| sprites | mean brightness change | ratio range | rim mean / inside mean |
|---|---|---|---|
| 12 buildings (GAPOWR to CA0001) | -0.11 % to +0.60 % | 0.83 to 1.12 | 0.96 to 0.99 / 0.99 to 1.01 |
| infantry E1, E2, CYBORG | -0.82 % to -0.07 % | 0.93 to 1.07 | 0.99 / 1.00 |
| SHP units MMCH, SMECH, JUGGER | -0.26 % to +0.25 % | 0.87 to 1.08 | 0.98 to 0.99 / 0.99 to 1.00 |
| smudges (3 craters, 2 scorch marks) | -1.12 % to -0.41 % | 0.90 to 1.07 | craters: left wall darker, right wall brighter (a dent, not a bump) |

### 14.4 Strength and colour from the map (tactical.cpp `Gpu_Sun_State`)

Once per frame, from the scenario's lighting in force. Ambient is `Scen->CurrentAmbientLight`, which walks
toward the ion storm's ambient when a storm starts and back when it ends, so the sun does not step (review
fix; the first version switched to `IonAmbientLight` at once). Ground, Level and the tints are the ion
storm's set while one rages, as the cells' own lighting takes them. The lightning flash is not read, so
lightning stays as it was.

    moon = max(night level, 1 - smoothstep(0.45, 0.85, Ambient - Ground))
    S    = SunShadingStrength x mix(1, 0.50, moon) x (1 - 0.45 x storm darkness)
           x clamp(0.85 + 8 x Level, 0.85, 1.15)
    rgb  = mix(day (1.03, 1.00, 0.96), moon (0.88, 0.96, 1.16), moon), then toward storm (0.92, 0.98, 1.10)
           by the storm darkness, x snow theatre (0.98, 1.00, 1.03), x (map tint / its luma)^0.5,
           scaled to luma 1, each channel clamped to 0.75 .. 1.30
    keep = mix(1, 0.60, moon) x (1 - 0.25 x storm darkness), toward 1 as SunShadingStrength falls below 1

Storm darkness is `IonStormClass::Render_Storm_Darkness` (ion storm, heavy rain or snow, dust storm). A night
map (Ambient less Ground at 0.45 or below) is lit by a full moon: half the relief, cool. `conditions.png`
shows the ratio under day, moon and storm.

### 14.5 Values (code/gpumaterial.h)

`SUN_WRAP` 0.50, `SUN_TILT` 0.60, `SUN_BIAS` 0.002, `SUN_RATIO_MIN/MAX` 0.82 / 1.18, `SUN_RIM_KEEP` 0.35,
`SUN_RIM_NZ_LO/HI` 0.55 / 0.90, `SUN_AO_REF` 0.94, `SUN_AO_NZ_LO/HI` 0.93 / 0.98, `SUN_NORMAL` {0.90
structure, 0.75 object, 0.45 infantry, 0.60 SHP unit}, `SUN_AO` {0.20, 0.15, 0.10, 0.15}, `SUN_SMUDGE`
{0.60, 0.10}, `SUN_VOXEL_REF` 0.89, `SUN_AMB_DAY/NIGHT` 0.85 / 0.45, `SUN_MOON` 0.50, `SUN_STORM` 0.45,
`SUN_LEVEL_BASE/GAIN/MIN/MAX` 0.85 / 8 / 0.85 / 1.15, `SUN_DAY_RGB`, `SUN_MOON_RGB`, `SUN_STORM_RGB`,
`SUN_SNOW_RGB`, `SUN_TINT_SHARE` 0.50, `SUN_VOXEL_MOON` 0.60, `SUN_VOXEL_STORM` 0.25.

Tuning: `SunShadingStrength` scales all of it; `SUN_NORMAL` sets the relief per class, `SUN_AO` the contact
shading, `SUN_MOON` and `SUN_MOON_RGB` the night look. After changing the ratio's constants, set the same
values in `modernization\tools\sunshade\sunshade_strips.py`, run it with `py` and look at the strips.

### 14.6 Cost [E, nothing measured]

* GPU, sprite pass: per opaque true-colour sprite pixel, one RGBA8 point fetch from the material page (the
  texel the glow and unit blocks read too, so mostly a cache hit) and about 40 ALU operations; voxel pixels
  about 6. At 3840 x 2160 with 3 to 5 million sprite fragments a frame, roughly 0.05 to 0.2 ms on a current
  desktop GPU. Terrain: nothing (two uniform values change). No new pass, texture or render target.
* CPU: `Gpu_Sun_State` twice a frame (a few dozen float operations), one 9 x vec4 uniform per sprite batch,
  and for each TC32 infantry record not lit by a lamp, the 8-bit frame placement it already made when lit.

### 14.7 Limits

* The maps are inferred, not modelled. A large flat wall has a flat normal, so the sun cannot tell the left
  wall of a box from its right; it shades edges, ribs, domes and luminance relief. The painted light still
  carries the walls.
* The luminance half of the baked normal turns busy painted texture (CA0001's city roof) into a fine mottle
  of a few percent.
* The direction is fixed by the art; maps cannot move it. Strength and colour follow the map.
* Infantry maps are weak at 10 to 15 px; their strength is the lowest.
* Smudges average 0.4 to 1.1 % darker: their AO is below the structure mean the AO term is set to.
* Lamp shading in the light pass still uses its 45 degree sprite basis.
* The water's sun glints keep their own direction (14.1).
* Building animations keep normals inferred in the extraction palette (section 13, still open).
* Nothing was run: every statement about the picture is unverified on screen.

Changed: code/gpumaterial.h (`SUN_*`); gpusprite.h/.cpp (`GpuSunState`, `GpuSprite_Set_Sun`, `u_spriteSun`,
TC32 map placement in daylight); code/shaders/fs_gpusprite.sc (`Sun_Wrap`, `Sun_Ratio`, voxel shade, sun
block); tactical.cpp (`Gpu_Sun_State`, the per-frame call, the terrain view); gputerrain.h/.cpp
(`GpuTerrainView::Sun`, relief direction); options.h/.cpp; shellsetup.cpp. Tools:
`modernization/tools/sunshade/measure_light.py` and `sunshade_strips.py`. Evidence:
`modernization/docs/_triage/evidence/sunshade/`.

## 15. Final completeness review (2026-11-16; built, not run)

The review checked every item of the user's list end to end (pack, load, sample, visible contribution) and
the three stages against each other. Summary and test list: `docs/_triage/done/b26-matmaps-final.md`. Three
changes:

### 15.1 The project's loose art had no maps (LOOSE.MATP)

The packs were baked from the MIX extraction (`modernization/graphics`), so art the project ships as loose
files beside Game.exe was never baked: the Chem Spray infantry `WEEDGUY.SHP`, the Nod sensor array
`NADPSA.SHP`, `NTDPSA.SHP` and their buildups `NADPSAMK.SHP`, `NTDPSAMK.SHP`, the Tiberium-mutated trees
`TREEnnTC` and `TREEnnTI` (.TEM and .SNO, 100 files), and the garrison barricade `GARBARR.SHP` and flag
`GARFLAG.SHP`. Most of them were also loaded past the retrieve hook (`terrtype.cpp` `Terrain_Image`, the
demand-load paths of `BuildingTypeClass::Get_Image_Data` and `Get_Buildup_Data`, the two garrison shape
loaders in `building.cpp`), so a pack entry alone would not have reached them; WEEDGUY comes through
`Retrieve_Or_Loose`, which already calls the hook. Those loaders now call `GpuMaterial_On_Shp_Retrieved`
with the file name.

`modernization/tools/matbake/bake_loose.py` writes each loose SHP in the extraction's layout under
`modernization/graphics_loose` (gcommon.py's decoder, the extraction's palettes and house masks) and bakes it
with `matbake.bake_shp`, into `C:\Westwood\SUN\MatMaps\LOOSE.MATP`. The six earlier packs are untouched.
`bake_loose.py --check` proves the path first: re-extracting SLAV.SHP and E1.SHP and baking them gives the
INFANTRY.MATP entries byte for byte (and GADPSA, TREE01.TEM and TREE05.SNO equal their STRUCT and OBJECTS
entries). Classes: WEEDGUY infantry (id 3); the sensor arrays structures (id 2; emissive by the stage 2 rule,
42 texels on NADPSA, none on the buildups); GARBARR and GARFLAG structures with emissive forced to zero (a flag
is cloth in house colour); the trees objects (id 4, ISOTEM/ISOSNO palette as their originals). 107 entries,
508 frames with data, 1.6 MB raw, 0.45 MB on disk.

The demand-loaded sensor array art is freed on a theatre change and reloaded at a new address; the reload
registers again. The entry for the freed address stays until other art is retrieved there, and the canvas
and frame-count test in `GpuMaterial_Find_Frame` keeps it from applying to different art.

### 15.2 The Tiberian Fiend takes the sun

The sun block skipped every effect-tagged record but foliage and the Tech Center dome, so the Tiberian Fiend
(DOGGIE, an infantry type with maps) had lamp shaping but no sun. Its effect (kind 6) only recolours the
pixel, so the gate in fs_gpusprite.sc now admits kinds 6 and 7. Waterfall, vein, veinhole and floater stay
out (the floater is drawn as a voxel; the others have no maps).

### 15.3 The ground relief turns only with the sprites

The relief took the sun's direction whenever the option was on, while the sprites take the sun only in
frames that run the light pass. It now also needs `_GpuLights` (tactical.cpp), so if the light pass cannot
start, ground and sprites both keep the old look (14.1).

## Building animation lamps by day (2026-11-19, i19-render-light R3; built, not run)

The glow of baked emissive pixels was scaled by the scene's darkness, so a beacon frame (the
Construction Yard's GACNST_A and GACNST_C) showed nothing by day. A building's animation frames
are now marked as lamp frames (anim.cpp passes `lamp` to `GpuSprite_Set_Emissive`; the record
carries the level plus 2). In the sprite pass a lamp frame's glow keeps at least `EM_LAMP_DAY`
(0.60) of the darkness and lifts by `EM_LAMP_LIFT` (3) x `EM_LIFT`, up to 36 % at full glow. Body
art (windows, signs) is unchanged and still glows only at night. The lamp flares thrown from
animation frames (blinkers) now keep half their strength by day (`0.50 + 0.50 x night`, was
`0.20 + 0.80 x night`). Both need "Building lights at night" on. Which buildings gain a visible
light: those whose animation frames carry baked emissive pixels or lamp palette indices
(`Structure_Lamps(..., true)`); the frames were not enumerated here.

## 16. Structure coverage audit and STRUCTX.MATP (shadow-1273, 2026-12-03; pack checked in a bench run)

The owner: "Make sure ALL structures were lightmapped using the construction yard's method." The audit, its table and the file list for the release step are in `_triage/structure-lightmap-audit-1273.md`.

- `tools/matbake/structure_audit.py` lists every `[BuildingTypes]` entry of the rules the game reads (187), resolves the art as the engine does (rules `Image=`, art.ini `Image=`, `NewTheater`, `Theater`, `Buildup`, `BibShape`, the animation keys of `builtype.cpp`, `DoorAnim`, `UnderDoorAnim`, `DeployingAnim`, rules `TurretAnim=`) and tests each file as the loader does (name, canvas, frame count). `--packs` takes several folders; a later one wins, as a later pack does.
- Found without a map: two bodies (Tiberium Spike CASPIK/CTSPIK, Dropship Bay GTDROP), 14 build-up files (the Construction Yard's GACNSTMK/GTCNSTMK among them) and 5 turret animations. The MIX export files those build-ups and turrets under `anims` or `other_shp`, and `matbake.py` bakes an anim only when an art.ini `*Anim` key names it.
- `tools/matbake/bake_structure_extras.py` bakes them as buildings (unit palette, as the house drawer draws a build-up and a turret) into a pack of its own, `STRUCTX.MATP` (22 files, 511 frames with data, 1.27 MB). The seven earlier packs are untouched.
- Both steps of the installed STRUCT.MATP are applied: matbake's bake, then the lamp pass of `emissive_extra.py` (13.1; the installed pack went through it on 2026-11-27). `emissive_extra.py` exposes the pass as `add_lamp_emissive`; its own command line is unchanged and gives the installed pack back byte for byte. The lamp pass raised 823 pixels in five of the 22 files (CASPIK, CTSPIK, DJUGG_A, OBL1_C, OBL2_C); build-ups never glow.
- `--check` re-bakes GTCNST.SHP, GAPOWRMK.SHP and DJUGG.SHP (a body the lamp pass changed) and compares them byte for byte with STRUCT.MATP.
- Left without data by rule: frames of one or two colours (11 lamp-dot animation files and GAPAVE's one pixel placeholder).
- `matbake.py` and `bake_loose.py` take their folders from `tools/sunpaths.py` (they still named the pre-cleanup `C:/Westwood/SUN/modernization`); `bake_loose.py` reads the project art from `game-src/PCACHE` first and takes `--out`.
- The loader looks for `MatMaps` beside the exe and then under the working directory, not under `-DATADIR`: a bench run from a scratch copy loads no pack unless the packs are copied to `<GameDir>/MatMaps`.

## Bridge decks in the G-buffer (decklight-2600, 26.12.14; checked in bench captures)

A bridge deck (high or low; the `Deck` batch, `cell.cpp` `GpuSprite_Set_Deck`) writes depth over the terrain but had no baked texel, so the G-buffer kept the terrain's texel under another key and the light pass took the deck for an upright object: a tower or post pool reached the bridge head and stopped in a straight line at the first deck cell. The material view now draws deck batches with `u_spriteMat.y = 3` (`GPU_SPRITE_MAT_DECK`, `gpuspritebatch.h` `GpuSprite_Mat_Main_Mode`; written whether or not the baked page is loaded): ground id 1, a flat normal (128, 128), A's low bits 3 and B = the deck's depth key low byte + 128.

- The terrain never writes low bits 3 (bridge-head piece 1 and water rock 2 exclude each other), and the offset key byte fails the "terrain's own key" test of `fs_waterfx.sc` `Refl_Kind_Geom`, so the reflections keep taking a deck for a level sprite (kind 2), as before.
- `fs_worldlight.sc` reads that texel with its own key as ground (`deck_px`). Where the deck stands more than about two levels over `Ground_Height` (eased over 156 to 260 leptons, `deck_up`), a tower disc keeps the cut above its pool and a point light (posts, lamps, flashes) whose source lies 56 to 160 leptons and more below the deck top fades out, so a lamp on the gorge floor, the shore or the water under a span does not light the deck. The deck's side face is part of the same sprite and decodes at deck height, so it follows the same rules.
