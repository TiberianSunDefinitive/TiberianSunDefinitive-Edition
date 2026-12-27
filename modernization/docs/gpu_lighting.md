# GPU world view lighting (2026-11-14)

The user's request: "Continue, integrate lighting modifications too." The lighting work done for the
CPU picture (structure lights with power response, lamps on structure art, light tower pools,
vehicle and infantry head- and taillights, transient flashes, Tiberium) now reaches the GPU world
view as real lights: applied per pixel at each pixel's world position (rebuilt from the world
depth target), height aware, with per-object light for units, and an emissive term.

Tags: [V] verified by reading code, [B] built (build_locked ERRORS:0, shaders compiled with
--Werror, 57 outputs), [A] assumed / not checked, [E] estimate. Nothing here was run: the game was
not launched and no screen was seen. Every visual statement is unverified on screen.

## 1. Where it runs, and where it does not

- Only on frames where the GPU draws the world: `GpuSprite_Skip_Cpu` (GPU world view on, not a
  compare frame, overlay layer available), Modern HD visual mode, the light program built, and the
  world depth target sampleable (`GpuTerrain_Get_World_Depth`). tactical.cpp `_GpuLights`. [V]
- View off (normal play): `_GpuLights` is false, the gather runs exactly as before, the glows go
  to the composite or the GPU post layer as before, `GpuLight_Clear` empties the lists and the
  backend never submits the pass (no world pieces). Byte-for-byte unchanged by reading: every new
  path is behind `_GpuLights`, the world pieces, or a zero gain / zero flag. [V, not run]
- Compare frames (`[Debug] CompareInterval`): `GpuSprite_Skip_Cpu` is false on them, so the old
  glows, the old ground glow pass and the parity sprite pass run; the parity figures still
  measure CPU equivalence. The only change those frames see is the world target's alpha (cleared
  to 0, terrain no longer writes alpha); the compares read RGB only (`GpuTerrain_Bgra8_To_Rgb565`). [V]
- Classic visual mode: no lights at all, as before. [V]
- First frame after the view comes on: the world depth is not ready yet, so that one frame uses
  the old ground glows. [V]

## 2. The light list (tactical.cpp gather, gpulight.h)

Two lists per rendered frame, filled by the existing gather code with its existing values
(positions, colours, strengths, power response, flicker, night ramps, fog/shroud/cloak tests,
bridge rules). Only how each light reaches the picture changed.

| source | before (GPU view) | now | kind / values |
|---|---|---|---|
| structure light source (rules LightIntensity) | screen glow under all sprites | WORLD, POINT at the structure's ground height (`Map.Get_Height_GL`) | reach as before (LightVisibility x 0.4, 384..1400) capped at the glow's 96 px limit (724 leptons), strength (0.32 + 0.18 bright) x day x power level, tint colour; owner = the structure |
| power response, flicker | in the strength | unchanged (same `level`, `Cell_Hash` flicker, no simulation random) | |
| lamps on structure art (structlights.cpp, body frame and blinking overlays) | not drawn at all in the GPU view | WORLD, FLARE: halo (6/10 px) and core (2/3 px) as on the CPU path, streak on strong body lamps | same colours (core washed to white), same damage flicker and broken lamps, same night ramp; hidden by anything with a nearer depth than the structure's front corner |
| light tower pool | screen glow 300 leptons | WORLD, two DISC lights: the CPU's Shaped_Draw spot (40 px half width = 302 leptons, flat to 0.82 then smooth rim; hot core 22 px = 166 leptons) | peak 0.46 x (0.55 + 0.35 night), colours (1, 248/256, 226/256) and (1/3, 82/256, 76/256) as the CPU disc; owner = the tower |
| headlight dots (one or two lamps) | screen glows | WORLD, POINT at the unit's height | reach DotReach, 0.60 x strength, (1, 0.93, 0.72) |
| headlight pools (near and far, march over the ground) | screen glows at the smoothed pool points | WORLD, POOL: the same smoothed pool (centre, reach, strength) as a ground disc, cut to its lamp's beam | lamp = nose (HeadFwd ahead) at the march's lamp height; direction = facing; beam falls with the march's slope; cut along the beam where a structure stopped it (+384 leptons, eased like the pools), else 2048 |
| taillights | screen glows | WORLD, POINT | as before (1, 0.07, 0.04), 0.65 x strength |
| Tiberium | haze only (GPU post) | haze unchanged, plus WORLD POINT lights flagged objects only | per 3x3 cell patch of the cells the haze scan visits: weighted centre, reach 512, dominant species colour (the glow species colours), strength = 0.07 by day to 0.34 at full night (tactical.cpp TIB_LIGHT_DAY / NIGHT, since tibfx-1602) x patch fill; spill reach 6 cells, share 0.60 |
| muzzle flashes, explosions, laser ends (dynamic lights) | GPU post glows (after the weather) | FLASH, POINT at the light's world point (height included) | glow radius and colour exactly as before (life fade, radius spread, peaks 0.70/0.62/0.55), reach = radius x 7.54 leptons; the old screen glow kept for unit pixels |
| sonic wave glows, firestorm wall, laser fence | GPU post glows | FLASH, POINT, as above | |

Hidden sources (verified by reading the gather): lights in shroud or fog, cloaked or hidden units,
unpowered or fogged towers and structures are skipped as before. New in the GPU view: flashes,
sonic waves, firestorm and fence glows in fog are skipped too (the old glows only tested
explored/in-map). [V]

Correction (2026-11-15, section 17): "cloaked ... structures are skipped" was wrong for
structures. The structure loop tested limbo, power, construction and shroud/fog at the centre,
but not cloak or `IsDown`: an enemy structure cloaked by a stealth generator (VISUAL_HIDDEN, not
drawn) still gave its light pool and threw its lamps as flares onto the empty ground where it
stands. In the GPU view it is now skipped by the draw's own test; the CPU path (view off) still
has the gap.

Limits: 2048 lights a frame (the WORLD list stops at 1792 so the FLASH list keeps 256), 64 lights
a tile, 256 rows of data texture; past them lights or tiles are dropped for that frame. [V]

## 3. The lighting model

### 3.1 World position of a pixel (fs_worldlight.sc)

The world depth key is `0x8000 - ground row + bias` for the terrain and for every upright sprite
that writes depth (structures, overlays, terrain objects): the ground row a pixel stands on. So
per pixel: ground row = `0x8000 + bias - key`, ground position = iso inverse of (screen x, ground
row) with TacPixel, height = (ground row - pixel row) / (pixels per lepton of height). The bias is
calibrated as the weather layer calibrates its particle depths: 48 bare-terrain samples through
`GpuTerrain_Ground_Depth`, median, rerun when the view moves or every 250 ms
(`Gpu_Light_Depth_Bias`). [V code; A that the median is stable on very hilly views]

Units, infantry and aircraft write no depth (`Techno_Draw_Object` passes zwrite false for them;
structures pass true) [V], so their pixels hold the ground behind them. They are lit per object
instead (3.4) and marked in the world target's alpha so the per-pixel pass leaves them alone.
Exception since vox-depth (2026-11-15): GPU voxel vehicles write per-pixel depth
(gpu_voxels.md section 10). Their key is the ground row less a third of the pixel's height, so
the height this pass would rebuild from it is 4/3 of the true one. Vehicles lit per pixel
(section 18) carry their lift in the G-buffer and rebuild the true position for the WORLD list
(the FLASH list uses the screen ellipse on them too); every other marked
pixel keeps the mark's priority: the WORLD list skips them, the FLASH list uses the screen
ellipse, the ground material test fails on their key. What their depth does change: a lamp FLARE behind a vehicle
is hidden by it (the FLARE test reads the key at the lamp).

### 3.2 Light shapes

All combine as repeated screen blends do (`1 - product of (1 - a)`, order independent), and the
pass blends on the scene with (ONE, INV_SRC_COLOR): dst + src (1 - dst), the glows' own formula.

- POINT: `(1 - d^2)^2` over a sphere of radius reach, height distance x 2 for ground lights
  (`GPU_LIGHT_POINT_KZ`), x 1 for flashes and Tiberium. On flat open ground at the light's height
  this is exactly the old glow's iso ellipse and falloff. Off the light's height it falls off:
  a pool stops at a cliff two levels up or down instead of spilling over it.
- DISC: ground disc lit evenly to 0.82 of its reach, then a smoothstep rim; ground more than
  60 leptons below it fades out over 120.
- POOL: the pool's ground disc `(1 - d^2)^2` (same as the old glow on flat ground), times:
  nothing behind the lamp (smoothstep -48..48 along the beam), nothing past the cut (64 lepton
  fade), nothing well above the beam (100 leptons above it, fading over 150: a plateau above the
  beam or a building's upper storeys), nothing far below the pool's own ground (a drop: fades
  over 40 + 0.6 reach). Ground that rises into the beam is lit where it meets it; the march still
  moves the pools to where the beam strikes, as before.
- FLARE: screen-space core/halo `(1 - d)^3` and the horizontal streak (110/256), as Shaped_Draw;
  visible when the depth at the lamp's pixel is not nearer than the structure's front corner
  (10 rows of slack) and not over a unit's pixel (alpha mark).
- Objects only (Tiberium): times smoothstep(30, 90) of the height above the light.

### 3.3 Occlusion and height, what was done

- Height: every light is evaluated at the pixel's rebuilt world position, so pools bend over
  ramps and stop at cliffs (height term, drop term, above-beam term). [V code, A on screen]
- Headlights and structures: the existing march stops the beam at a visible structure; the cut
  (+1.5 cells for its face) removes the beam's light from everything behind it, pixels and
  objects alike. [V]
- Units behind structures, for POINT and DISC lights: the per-object light samples the line from
  the light to the unit at 1/4, 1/2 and 3/4; a visible structure other than the light's own there
  blocks that light for the unit. [V]
- Per-pixel shadows from structures and high ground: added later the same day, see section 9.
  Still not done: light-from-the-side shading of facades (no normals; section 12). Bridges: the
  gather's existing bridge rules apply; the deck is not an occluder in the shader. The deck itself is a sprite
  record: from commit 8b804312 (built 0.2.19, not run) a high bridge deck is recorded on every GPU view render. Before
  that it was recorded once per game tick, so frames drawn between ticks lost the deck and the lights on it
  (dx12_gpu_plan.md section 12, 2026-11-20).

### 3.4 Per-object light (units, infantry, aircraft)

tactical.cpp `Gpu_Light_Object`, around each unit's, infantryman's and aircraft's `Render` in
`Draw_Objects`: every WORLD light (and last frame's Tiberium lights: they are gathered after the
objects are drawn) evaluated at the object's centre, 40 leptons up, with the same falloffs and the
occlusion above, combined as the screen blend combines them (S = 1 - product), handed to the
sprite pass as a gain `2.0 x S` per channel (`GPU_LIGHT_OBJECT_GAIN`). The sprite shader draws
those records as `min(colour x (1 + gain), 1)` and writes their coverage into the world target's
alpha (`GpuSprite_Set_Object_Light`, texel 7 of the sprite parameters, batches split on the mark,
`BGFX_STATE_WRITE_A` only for marked batches). A unit's own pools never light it (behind its lamp);
its own dots and taillights miss it (height term). Shadows drawn by the unit are marked at half
coverage, so the ground pass lights them at half strength, close to the old look (glow under,
shadow halving it). [V code, A look]

Why a gain on objects and the screen formula on the ground: the screen formula is what the ground
glows used, so flat open ground matches; on objects it would wash out dark outlines and house
colours (the user asked earlier for vehicles not to sit under glow). The gain keeps blacks black
and lifts mid tones about as much as the ground (a 0.3 pixel in a 0.3 light: 0.48 against 0.51 on
the ground). [E]

### 3.5 Emissive

- TC32 sidecar art (E1 today): the RG8 aux page's emissive plane. On light pass frames the sprite
  shader holds every emissive pixel's level scale at least at its emissive amount
  (`sc = max(sc, emissive)`): a fully emissive pixel keeps its art's own colour however dark the
  cell, instead of only being tint immune as before. Light pass frames only (`u_spriteTc.w`). [V]
- Light-source structures: the lamps found on their art (structlights.cpp) are FLARE lights,
  additive cores and halos that do not depend on the surface they sit on. [V]
  Placement (re-read 2026-11-15, section 17): lamp = cluster centre in the drawn frame, as an
  offset from the SHP canvas centre; body lamps from `Shape_Number()` of the building's image,
  overlay lamps from each building anim's current frame (`Start + Fetch_Stage()`). Screen point =
  `Coord_To_Pixel(Render_Coord())` of the building (the canvas centre sits there: footprint top
  vertex, height included) + the offset; for an overlay, the anim's own `Coord_To_Pixel(Render_Coord())`
  + its `YDrawOffset` + the offset. Exactly the points the CPU draws the body (BuildingClass::Render)
  and the anims (AnimClass::Draw_It) at; stored in view pixels (minus TacticalRect.X/Y), read by
  the shader in view pixels (`gl_FragCoord - u_wlView.xy`). No map, scroll or elevation term
  is missing or doubled. [V]
- 8-bit building art: the baked emissive maps (MatMaps\STRUCT.MATP) hold windows, lamps and signs lit at night, with extra lamp flares for clusters the palette scan misses (gpu_material_maps.md section 13).
- Future masks: any SHP that gets a TC32 sidecar (tc_registry, the same format as E1.TC32) can
  carry an emissive plane; nothing else is needed on the GPU side. For 8-bit art without a
  sidecar, lamps are found by structlights.cpp. No new art was made. [V for the path; the TC32
  loader was not re-read for other SHPs]

## 4. Grades, weather, interface, shroud

- WORLD list: drawn on the scene right after the world target and the scene effects (sonic,
  camouflage) and before the grade, the clouds, the dust and the weather particles, so it is
  graded, clouded and dusted exactly as the ground glows were (they were in the world target
  before the sprites). [V order in bgfxbackend.cpp]
- FLASH list: drawn where the transient glows were, after every weather operation and the haze,
  ungraded and unclouded, at the start of `Submit_World_Interface`, before the tracers. [V]
- Tiberium haze: unchanged (GPU post). [V]
- Interface: health bars, pips, brackets and talk bubbles are on the interface sprite layer,
  text, markers and lines are the CPU overlay and GPU overlay primitives, all drawn after both
  lists; nothing lights or grades them. [V]
- Soft shroud: still last over the world (after both lists, before the interface); shrouded
  pixels are covered. No light comes from a hidden source (2). A light's reach can spill a little
  into fog as the glows did; fogged objects that are not drawn cannot be revealed by it, and
  units under fog are not drawn at all. [V]
- A shell backdrop dimming the battlefield (menus over a held frame): since the evening update
  (section 11) both lists are drawn there too, dimmed with the world. [V]

## 5. Cost

- CPU, per rendered frame in the view [E]: the gather as before; per drawn unit one pass over the
  WORLD lights with a box reject (a few hundred units x up to ~1000 lights: under 0.5 ms worst,
  typically far less), three map lookups per lit light for occlusion; one hash insert per visible
  Tiberium cell; binning (counting sort, each light into its tiles); one data texture upload of
  the used rows (lights at 64 bytes, tile entries at 4 bytes: tens to a few hundred KB). The bias
  calibration is 48 lookups every 250 ms or pan.
- GPU [E]: one quad per 64 x 64 tile any light reaches, two draws per present (one per list, per
  piece). Per covered pixel two fetches plus five per light of its tile. A night base at 4K with a
  few hundred lights, a third of the view covered and ~6 lights a tile: ~70 M fetches, well under
  1 ms on the user's GPU. The sprite pass reads one more texel per pixel in true colour and splits
  batches around units (up to two more draw calls per drawn unit).
- Nothing at all when no light is in view: no upload, no draw. Normal play: no cost beyond a few
  flag tests and two vector clears per frame.
- Memory: data texture RGBA32F 1024 x 256 (4 MB GPU), made at the first frame with lights in
  view; CPU staging up to 4 MB worst case, typically under 0.3 MB; static vectors of lights.

## 6. Files

- New: code/gpulight.cpp, code/gpulight.h, code/shaders/fs_worldlight.sc (with vs_glow and
  varying_gpupost.def.sc).
- code/tactical.cpp: helper block (`Gpu_Light_*`), gather hooks (ground lights, lamps, tower,
  pools, Tiberium, flashes), per-object hook in `Draw_Objects`.
- code/gpusprite.cpp/.h, code/shaders/fs_gpusprite.sc: per-object gain and alpha mark, light
  frame flag, TC32 emissive.
- code/gputerrain.cpp: world target clear alpha 0, terrain no longer writes alpha (RGB unchanged).
- code/bgfxbackend.cpp: init/shutdown, the two submits.
- code/CMakeLists.txt (bgfx TU list, both shader include paths, shader job),
  modernization/tools/build_shaders.ps1 (shader list).

## 7. What differs from the old glows (by reading)

- Units are lit (gain) instead of standing unlit above the pools; the pools no longer show under
  a unit's body (they did not show there before either: the unit covered them).
- Off flat ground: pools follow ramps and stop at cliffs and drops; headlight beams stop at
  structures and do not light what is behind them; structure light pools fall off with height.
- Structure lamps (flares) are back in the GPU view (they were skipped there).
- The light tower pool is the CPU's crisp disc again in the GPU view (it was a soft glow there).
- 8 bits per channel, float falloffs, combined in one product: no 565 steps, no banding.
- Overlays and Tiberium crystals inside a pool are lit with the screen formula like the ground;
  structures with depth are lit per pixel at their facade's position (no per-face shading).
- Small elevated flashes (muzzles) now light little ground below them; the firing unit itself
  still gets the old screen-space flash.

## 8. What remains (updated in the evening, after sections 9 to 12)

(2026-11-15, late: tower shadows, unit shadows from lights, vehicle facing and building side and
height shading were added; see section 16, which supersedes the matching items below.)

- Done since: soft shadows from lights (9), simulated HDR (10), bloom (10), lights under a
  dimming menu backdrop (11).
- Light falling on facades by their facing: left out, see section 12.
- The WORLD list (steady lights), the Tiberium haze and the ion storm lightning flash are not
  routed through the HDR energy target (section 10.4); they stay 8-bit as approved.
- Unit shadows cast by lights (units as occluders): not done (section 9.5).
- Emissive for 8-bit art beyond the detected lamps (needs TC32 sidecars or masks).
- A by-eye check in game and a cost measurement (BENCH) with the view on at night, with a
  battle in view (flashes) and with a base at night (shadows). Nothing in sections 9 to 12 was
  run or seen.

## 9. Shadows from lights (2026-11-14, evening; built, never run)

The user's request: "Shadows, simulated HDR and whatever else." Tags as above: [V] read in the
code, [B] built, [A] assumed, [E] estimate. Build ERRORS:0, shaders 63 outputs with --Werror,
ctest 18/19 (netpacket fails: another session's network edits, not touched here).

### 9.1 Technique

Per pixel, per light that carries the new flag `GPU_LIGHT_SHADOW` (gpulight.h), the shader marches
the straight line from the pixel's rebuilt world position (section 3.1) to the light's shadow
source and compares it with an **occluder height map**: one value per map cell (512 x 512, R16,
bilinear), the height in leptons that blocks light there. Where the map stands above the line the
light is shaded. Chosen because the light pass already has every pixel's world position and
height, and the map needs no extra geometry pass, no shadow maps per light and no read-back. [V]

- Samples: from `SHADOW_START` (96 leptons) off the pixel (so a facade does not shade itself)
  to the source minus the light's clear radius, one every `SHADOW_STEP` (160 leptons, so a
  one-cell wall, which reads as a two-cell bump through bilinear filtering, is never stepped
  over), at most `SHADOW_MAX_STEPS` (12). [V]
- Soft edges: each sample shades by smoothstep(`SHADOW_BIAS`, `SHADOW_BIAS` + soft, occluder
  height minus line height), soft = `SHADOW_SOFT` (96) + `SHADOW_SOFT_GROW` (0.25) x the
  distance from the pixel: a penumbra that widens farther from the receiver, plus the cell-wide
  ramp of the bilinear map (about one cell, 34 px at native zoom). The light keeps the least lit
  sample (min). `SHADOW_DEPTH` 1.0: a full shadow removes the light entirely (the rest of the
  picture, ambient and the CPU's cell lighting, is untouched). [V]
- Only traced where the light's weight at the pixel is above `SHADOW_MIN_WEIGHT` (1/512). [V]

### 9.2 The occluder map (tactical.cpp Gpu_Light_Update_Occluders)

Render-only reads of the map, only on light pass frames (`_GpuLights`). [V]

- Ground: cell `Height` x `LEVEL_LEPTON_H`, so cliffs and plateaus block light (a pool below a
  cliff is shaded from a light on top). Under shroud the value is 0, so nothing unexplored casts
  a shadow (a missing shadow tells nothing). Refreshed 8 rows a frame (whole map in 64 rendered
  frames, about a second), whole on the first light frame and when the frame counter goes back
  (new game). A loaded save of a different map with a higher frame counter is fixed by the
  rolling refresh within about a second [A: no map-change signal used].
- Structures: every building that is active, not in limbo, not invisible in game, fully
  uncloaked (`Cloak == UNCLOAKED`) and whose centre is neither shrouded nor fogged raises its
  foundation rectangle (`Render_Coord` corner, `Width()` x `Height()` cells) to ground + 200 x
  art `Height=` (`ZHeight`, clamped 1..8; the same 200 leptons a unit BuildingTypeClass uses for
  its 3D size), walls 120. Last frame's raised cells are restored first, so sold, destroyed,
  cloaking or fogged-over structures stop casting at once. Fogged structures do not cast (they
  may have changed since seen). [V]
- Upload: only cells whose value changed, as one bounding rectangle per present
  (`GpuLight_Occluders_Changed`), into a 512 x 512 R16 texture (512 KB, made at the first light
  submit). Value = leptons x 16 (`GPU_LIGHT_OCC_SCALE`). [V]

### 9.3 Which lights cast, and from where

| light | shadow source | clear radius |
|---|---|---|
| structure light (rules LightIntensity), POINT | its point + `SHADOW_STRUCTURE_LIFT` (0.75) x 200 x art Height= | half the foundation diagonal + 64 leptons (its own building never shades it) |
| headlight dots, taillights, other ground POINT lights without an owner | point + `SHADOW_UNIT_LIFT` (24) | 0 |
| headlight pools, POOL | the lamp (nose, beam lamp height) | 0 |
| FLASH list (muzzle flashes, explosions, laser ends, sonic, firestorm, fence) | point + `SHADOW_FLASH_LIFT` (48) | `SHADOW_FLASH_CLEAR` (64) |
| light tower pools (DISC), Tiberium (objects only), structure lamps (FLARE) | none: no shadows | |

Light tower discs are left out because their source is the tower's lamp, not the pool's centre,
which the DISC record does not carry; the beam is aimed and short. [V]

### 9.4 What it does not change

- Unit, infantry and aircraft pixels: the WORLD list leaves them to the per-object light (its
  existing CPU line-of-sight test against structures, section 3.3); in the FLASH list they keep
  the old screen ellipse, unshadowed (their depth is the ground behind them). [V]
- The baked art shadows of units and buildings are pixels of the world target like any other;
  a light that is shadowed simply does not lift them, a lit one lifts them as before (section
  3.4, half-coverage mark). Nothing else draws or removes them. [V]
- Nothing hidden casts: structures under fog or shroud, cloaked ones, and the ground under
  shroud are not in the map. [V]

### 9.5 Unit shadows from lights: not done

Units write no depth and are not in the occluder map. Adding them as one raised cell each would
cast square, cell-sized shadows that jump from cell to cell as they move; a proper version needs
a per-unit footprint at sub-cell resolution. Left out on purpose.

## 10. Simulated HDR and bloom (2026-11-14, evening; built, never run)

### 10.1 What is accumulated in float, and the curve

The FLASH list (muzzle flashes, explosions, laser ends, sonic waves, firestorm and laser fence
glows) no longer blends onto the 8-bit scene. Its lights write their **energy** into a float
target the size of the world target (RGBA16F, view `VIEW_HDR_ENERGY`):

    E = sum over the pixel's lights of -ln(1 - a),   a = min(colour x weight x shadow, HDR_A_MAX)

E is unbounded: three overlapping explosions really are "brighter than white" there. The resolve
(`fs_hdrresolve.sc`, drawn where the FLASH list used to be drawn) shows it with the exponential
tone curve applied to each pixel's headroom:

    D = S + (b - S) (1 - exp(-E'))     S: the scene pixel as it stood (8-bit copy)
                                        b: backdrop brightness (1 in play)
    E' = E + HDR_SPILL x max(max(E) - HDR_HOT, 0)  (to every channel)  + bloom

### 10.2 How "unlit pixels do not change" is guaranteed

- A pixel with E' = 0 (no flash and no bloom reaches it) is **discarded** by the resolve: the
  scene keeps the exact bytes it had; nothing is written. Pixels outside the resolve rectangle
  (flash tiles plus 128 px) are not drawn at all. With no flash in view nothing of this runs. [V]
- The curve is the identity at E' = 0 for any S, with slope (1 - S) there: no step at the edge of
  a flash, and no shift of S, so the art, the CPU's cell lighting, the WORLD lights and the
  approved weather grades are never re-mapped. [V]
- More than that: while E' = E (E <= HDR_HOT at the pixel and no bloom reaching it from a nearby
  pile-up: every flash on its own), D is
  algebraically the screen blend the FLASH list used before, S + (1 - S)(1 - prod(1 - a)), since
  exp(-E) = prod(1 - a). Flashes that stay in range therefore look as they did, up to float
  rounding (RGBA16F, ten mantissa bits: well under one 8-bit step) [V maths; A rounding not
  measured]. The user had asked for less intense flashes; this does not make them stronger.
- Only energy past `HDR_HOT` = 2.6 (exp(-2.6) = 7.4 %: today's picture already shows 92.6 % of
  the headroom there; chosen above any single flash: the gather caps a flash's strength at 0.92,
  -ln(0.08) = 2.53) changes anything: the hottest channel's excess spills `HDR_SPILL` (0.30)
  into all channels (overlapping orange explosions get a whiter core instead of a saturated
  orange one) and feeds the bloom. D never exceeds b.

### 10.3 Bloom

- Source: only max(E - HDR_HOT, 0) per channel (fs_hdrbloom.sc mode 0). Bright daylight ground and
  snow have E = 0 (they are not lights) and cannot bloom. A single flash cannot bloom either:
  muzzle / explosion / laser peaks 0.70 / 0.62 / 0.55, x (1 + 0.35 night), capped at 0.92
  (E <= 2.53 < 2.6); firestorm 0.40, laser fence 0.35, sonic waves at most 0.42. Only piled-up
  flashes (and, rarely, a flash core overlapping its neighbours) bloom. [V, gather re-read]
- Chain: energy -> 1/2 -> 1/4 -> 1/8 -> 1/16 (four bilinear taps one source texel off the
  pixel's centre: a 4 x 4 box going down), then up 1/16 -> 1/8 -> 1/4 -> 1/2 with the same taps
  (a tent), each level added onto the one below (views `VIEW_HDR_BLOOM0` to +6). The resolve
  samples the half-size level bilinear and adds `BLOOM_GAIN` / 4 (0.45 over the four summed
  levels) of it to E' as energy, so it lifts only the headroom of what surrounds a hot spot,
  exponentially limited, never to clipped white. Formats: R11G11B10F (RGBA16F if not renderable).
- Reach: the blur's reach is under 128 px at native 4K; the resolve covers the flash tiles plus
  `BLOOM_MARGIN` (128 px), clipped to the world pieces.
- Shroud and hiding: bloom is drawn before the soft shroud, which still covers shrouded pixels
  per pixel; its only sources are FLASH lights, which the gather already takes only from visible,
  unfogged points, so nothing hidden can bloom into view (only the soft halo of a visible flash
  spills, as its light already did). [V]

### 10.4 Not routed through the float target, and why

- WORLD list (structure lights, pools, head- and taillights, Tiberium object light): applied
  before the grade, clouds and dust, which must shade it (weather_audit.md section 9); the energy
  target is ungraded. These are steady lights of peak 0.3 to 0.6 whose sums do not reach
  HDR_HOT except where several overlap; they stay 8-bit, screen-blended as approved.
- Tiberium field glow (GpuPost, peak 0.05 by day to 0.45 at night, tibglow.h) and the ion storm lightning flash (weather
  layer, an approved grade): both bounded well below white by design and part of the approved
  weather look; routing them would change approved grades. Left as they were.

### 10.5 Interface and draw order (read in bgfxbackend.cpp)

Views: ... `VIEW_POST` (7, haze), `VIEW_HDR_ENERGY` (8), `VIEW_HDR_BLOOM0`..+6 (9 to 15),
`VIEW_POST_OVERLAYS` (16), `VIEW_ZOOM` (17), `VIEW_PRESCALE` (18), `VIEW_PRESENT` (19); renumbered
from 8..11; no other file uses fixed view numbers (searched). In `VIEW_POST_OVERLAYS`,
`Submit_World_Interface` draws: the HDR resolve (or, if the HDR targets cannot be made, the FLASH
list's screen blend as before), then the tracers and projectile glows (GpuPost light FX), the
soft shroud, the interface sprite layer (health bars, pips, brackets), and the keyed overlay /
GPU overlay primitives (text, order lines, rubber band). The resolve's scene copy is a blit,
which runs before that view's draws, so it holds exactly the picture the FLASH list used to
blend onto. Nothing of the interface is in it, and nothing after it is tone mapped, bloomed or
shadowed. The sidebar is outside the world pieces (scissored). [V]

### 10.6 Normal play and compare frames

View off: `_GpuLights` is false, the lists are empty, `World_View_Pieces` is 0, so the energy
view, the bloom views, the resolve and the occluder update are never reached; the only change is
the view numbers (an id, not output). Compare frames: the lists are cleared (`GpuLight_Clear`),
so nothing is submitted. [V, not run]

## 11. Lights under a dimming menu backdrop (2026-11-14, evening; built, never run)

While a shell backdrop dims a keyed world by b (`_OverlayBrightness`), both lists now draw:
the WORLD list with blend (FACTOR = b, INV_SRC_COLOR): dst + lit (b - dst), which is the screen
blend of the undimmed picture, dimmed by b; the FLASH list's resolve with b in the curve (above),
or the same factor blend when the HDR is not available. b >= 0.999 uses the old blend state, so
play is unchanged. The lists are the held frame's (they stay staged until the next rendered frame),
so the lights freeze with the held picture. Scene effects (sonic, camouflage) are still skipped
while dimmed, as before. [V]

## 12. Facade shading by direction: left out

The world depth gives every pixel of a structure the single ground row the sprite stands on
(section 3.1), so facade, roof and any protruding parts all rebuild to one vertical plane at the
building's front corner row. Without normals the shader cannot tell a left face from a right face
or a roof; a guess from the screen position relative to the front corner would shade roofs, domes,
towers and irregular art wrongly. It needs per-pixel normals (new art or a normal-from-depth pass
that the single-row depth cannot give), so it was not done.

## 13. Values chosen (all in gpulight.h namespace GpuLightLook, uploaded as uniforms)

| value | | meaning |
|---|---|---|
| SHADOW_START | 96 leptons | first sample off the pixel |
| SHADOW_STEP | 160 leptons | sample spacing |
| SHADOW_MAX_STEPS | 12 | most samples per light per pixel |
| SHADOW_BIAS | 72 leptons | occluder must stand this far above the line to start shading |
| SHADOW_SOFT | 96 leptons | soft band near the pixel |
| SHADOW_SOFT_GROW | 0.25 | soft band growth per lepton of distance |
| SHADOW_MIN_WEIGHT | 1/512 | weaker lights are not traced |
| SHADOW_DEPTH | 1.0 | share of the light a full shadow removes |
| SHADOW_STRUCTURE_LIFT | 0.75 | structure light source height, share of 200 x Height= |
| SHADOW_UNIT_LIFT | 24 leptons | head-/taillight dot source above its point |
| SHADOW_FLASH_LIFT | 48 leptons | flash source above its point |
| SHADOW_FLASH_CLEAR | 64 leptons | flash clear radius |
| HDR_HOT | 2.6 | energy past which a pixel counts as beyond white (above any single flash) |
| HDR_SPILL | 0.30 | hottest channel's excess poured into all channels |
| HDR_A_MAX | 0.999 | one light's share cap (keeps E finite) |
| BLOOM_GAIN | 0.45 | bloom added back as energy (divided by the four levels) |
| BLOOM_MARGIN | 128 px | resolve reach past the flash tiles |
| GPU_LIGHT_OCC_SCALE | 16 | occluder map units per lepton |

## 14. Cost of sections 9 to 11 [E, nothing measured]

- View off: none (flag tests only; nothing new runs).
- Shadows, CPU: 4096 cell reads a light frame for the rolling ground refresh plus one pass over
  the structure list (a few hundred buildings, a few cells each): about 0.05 to 0.1 ms; the first
  light frame of a map reads all 262,144 cells once (a few ms, once). Upload: usually nothing or a
  few cells; a full 512 KB once.
- Shadows, GPU: per lit pixel and shadowed light, 1 to 12 bilinear reads of a 512 KB texture
  (steps = distance / 160). A night base at 4K with a third of the view under ~6 lights a tile:
  roughly 100 to 200 M extra reads, about 0.5 to 1.5 ms on the user's GPU. With no light in view:
  nothing (no tiles, no draws).
- HDR: only on presents with a flash in view. Energy pass: the FLASH tiles once (what the old
  screen pass cost), into a world-size RGBA16F target (one clear, about 60 MB at 3840 x ~2000).
  Bloom: seven full-target quads from half size down, about 3 M pixels x 4 taps: about 0.1 to
  0.2 ms. Resolve: one blit and one quad over the flash box plus 128 px; 3 reads a pixel.
  Total with a battle in view: about 0.3 to 0.6 ms more than the old FLASH pass.
- Memory (made at the first flash, freed after about 1800 presents without one): energy ~60 MB,
  bloom ~11 MB (R11G11B10F), scene copy ~30 MB. Occluder map 512 KB GPU, 1.5 MB CPU.

## 15. Files (sections 9 to 11)

- code/gpulight.h: GPU_LIGHT_SHADOW, GpuLightLook values, ShadowZ / Clear, occluder map API,
  HDR API, brightness on GpuLight_Submit.
- code/gpulight.cpp: occluder texture and upload, shadow uniforms, energy mode, HDR targets,
  bloom chain, resolve, dimmed blend.
- code/shaders/fs_worldlight.sc: Shadow(), energy output. New: fs_hdrbloom.sc, fs_hdrresolve.sc.
- code/tactical.cpp: shadow fields on the gathered lights, Gpu_Light_Update_Occluders.
- code/bgfxbackend.cpp: view renumbering, HDR submit after VIEW_POST, resolve in
  Submit_World_Interface, WORLD and FLASH lists under a dimmed backdrop.
- code/CMakeLists.txt, modernization/tools/build_shaders.ps1: the two new shaders.


## 16. Round of 2026-11-15 (late): tower shadows, unit shadows, vehicle facing, building side and height

The user approved four items; all four are built (build_locked ERRORS:0, shaders 63 outputs with
--Werror, ctest 18/19 with only netpacket failing, from another session's network edits). Nothing
was launched or seen; every look statement below is unverified on screen. Tags as before: [V] read
in the code, [E] estimate, [A] assumed. This section replaces the "left out" notes of 9.3 (tower
discs), 9.5 (unit shadows) and 12 (facade shading) for what it covers. GPU world view only; view
off, compare and parity frames reach none of it (every new path sits behind `_GpuLights`,
`VoxelTc::Enabled` or a record flag that is only set on light frames). [V]

### 16.1 Light tower pools cast shadows

- The DISC record now carries the lamp (`LampX/Y/Z`, data texels t3.xy and t2.y) and a clear
  radius (t2.z) and the `GPU_LIGHT_SHADOW` flag. Lamp = the tower's `Center_Coord()` plus
  `SHADOW_TOWER_LAMP_Z` (430 leptons): the point the game itself draws the beam lines from
  (blight.cpp `BuildingLightClass::Draw_It`, `there.Z + 430`). No rules key was added and no art
  value was needed; art Height= is not used for the lamp. Clear radius = half the tower's
  foundation diagonal + 64, as for structure lights (its own tower never shades its pool). [V]
- fs_worldlight.sc DISC calls the existing `Shadow()` from the lamp to each pool pixel, after the
  ground-only fade, so buildings and high ground between lamp and ground cast soft shadows into
  the pool with the existing penumbra (`SHADOW_SOFT + SHADOW_SOFT_GROW` x distance, which widens
  the farther the receiver is from the occluder, i.e. away from the lamp). [V]
- Open ground: nothing in the occluder map stands above the ray, `Shadow()` returns 1 and the
  pool is the same as before (soft, ground only, 45% flat core). [V by reading; not seen]
- Per-object light of units in the pool is unchanged (its structure test still runs from the
  pool centre).

### 16.2 Units cast shadows from lights

Units stay out of the cell height map. Each vehicle, aircraft and infantryman casts a projected
silhouette from its strongest lights; the light pass reduces only that light's own weight at the
pixel, so nothing goes below the unlit picture. [V]

- Picking (tactical.cpp `Gpu_Light_Object`, at record time): every WORLD light whose shadows are
  traced (POINT ground lights, POOL headlight pools, tower DISCs; not Tiberium, not flares, not
  the FLASH list), whose light on the ground at the unit (peak channel x weight at the drawn
  position + 8 leptons) is at least `CAST_MIN`, which a structure does not block (existing
  three-sample test), and whose source is more than `CAST_OWN_RADIUS` (160) from the unit (its own
  lamps). The `CAST_LIGHTS` (2) strongest are kept. Strength = smoothstep(`CAST_MIN` 0.03,
  `CAST_FULL` 0.15) of that light, so shadows fade as a light weakens or the unit moves away. [V]
- Position: the unit's drawn position (`RenderInterp::Lerp` when smoothed, else its centre), so
  the shadow moves continuously with the drawn unit, never by cells. [V]
- Source: POINT its shadow source (X, Y, ShadowZ); POOL and DISC their lamp. [V]
- Shape. Vehicles and aircraft: the unit's own 8-bit image in the sprite atlas (every opaque,
  non-darken, non-index-0, non-cloak-tagged record drawn while the unit's casters are set;
  so body, turret and barrel cast; the game's own darkened sun shadow does not). Infantry: a soft
  upright ellipse (`CAST_INF_RADIUS` 30 x `CAST_INF_HEIGHT` 140 leptons, edge `CAST_INF_SOFT`
  0.35): an infantry image is 10 to 15 pixels wide and its outline would read as a thin smear,
  and E1 is drawn from TC32 art, which is not in the 8-bit atlas. [V]
- Projection (fs_worldlight.sc `Caster_Occ`): the silhouette stands upright through the unit
  across the light's ground direction. For a pixel behind the unit (as the light sees it), the
  ray from the pixel to the source crosses that plane at (u across, h up); the image pixel read
  is the unit's screen point + (u x 24/256 x sqrt 2, -h x pixels per lepton of height). This is
  the outline sheared and stretched along the ground away from the light (longer when the
  source is low). Five atlas taps, spread `CAST_SOFT_PX` (1.25 px) + `CAST_SOFT_GROW` (0.008 px
  per lepton from the unit): soft edges that widen away from the unit. A full shadow removes
  `CAST_DEPTH` (0.85) of that light; several units' shadows from one light do not stack (max).
  Length at most `CAST_MAX_LEN` (768 leptons, three cells), fading over its last 40%. [V]
- Flying aircraft: they fall out of the same projection (the plane stands at their altitude);
  with lamps lower than an aircraft the ray passes below it and nothing is cast. [V maths]
- Hiding: only units the tactical draw loop draws (fogged and hidden ones are skipped there);
  cloaked or cloaking units (`Cloak != UNCLOAKED`) cast nothing, tagged cloak images are left
  out too. Fog and shroud: before a shadow is made its length is cut before the first fogged,
  shrouded or off-map cell, sampled every `CAST_FOG_STEP` (128 leptons) along its middle and
  both widening edges; a shadow shorter than 32 leptons is dropped. This is sampled, not per
  pixel (a fogged cell narrower than the sampling between the edge lines could still receive a
  sliver of shadow) [A]. Shrouded pixels are covered by the soft shroud afterwards as before.
- Lifetime: tactical.cpp captures plain values (`GpuLightCaster`), gpusprite.cpp copies them
  into the records, the bake adds each record's atlas place and hands them to the light pass
  (`GpuLight_Add_Caster` / `GpuLight_Finish_Casters`), which bins them into the WORLD tiles
  (sorted by light, at most `CAST_MAX_PER_TILE` 32 a tile, `CAST_MAX` 1024 a frame) and appends
  them to the staged data texture. Presents read only that data and the atlas, whose places stay
  valid until the next bake. [V]
- The game's sun shadow for units is untouched (its records are still drawn as before). [V]

### 16.3 Direction-aware light on vehicles (voxels)

Feasible: the per-voxel normal index is in hand where the true-colour plane is written
(voxlib.cpp `Draw_Voxel_Tc_Plane`, byte 3 of each voxel), and the section's full transform
(object, slope, view, HVA) is known in `Prep_For_Object`. [V]

- Per section (render-only, true-colour view frames only): every normal of its set (36 TS or 244
  RA2) is rotated into the voxel view's screen frame (x right, y up, z toward the viewer; the
  view's z sign taken from where world up leans) and encoded in one byte (octahedral 15 x 15,
  codes 1..225, 0 = none; `VoxelTc::Normal_Code`), table `VoxelTc::NormalViewCode`. [V]
- The plane's free top byte now carries that code; `Build_Image`, the turret compositor
  (`Composite_Plane`/`Composite_Image`, new parallel byte plane), the CPU cache
  (`VoxelTcCache`, a third byte per drawn pixel) and `GpuSprite_Voxel_Tc_Next` carry it through;
  the GPU voxel page keeps it in its alpha byte, which was a constant 255 and was never read.
  Content-keyed blocks hash the normals too. [V]
- Per object (tactical.cpp `Gpu_Light_Object`): the lights' main direction (directions to each
  light's source weighted by its share at the unit), turned into the same screen frame (lepton X
  goes right-down the screen, Y left-down; the elevation from the voxel view matrix,
  `VoxelTc::View_Up`), and its share = |sum| / total (lights on opposite sides cancel). Stored
  in free record slots (texel 6 z/w, texel 4 w). [V]
- fs_gpusprite.sc: for voxel twin pixels with a normal, lit per object, the object light's gain
  is scaled by mix(1, k, share x `DIR_STRENGTH`), k = mix(`DIR_FLOOR` 0.55, `DIR_PEAK` 1.75, f),
  f = clamp((n . L + `DIR_WRAP` 0.5) / 1.5). Soft wrap: faces away keep 55% of the added light,
  coarse normals degrade gently. Over evenly spread normals f averages 0.375 and k 1.0, so a
  vehicle's overall lift is about what it was. [V maths, A on screen]
- Unchanged: the vehicle's base shading (the CPU/VPL shade code) is untouched; only the added
  object gain is shaped. A vehicle with no light on it has zero gain and is the same pixel for
  pixel. Units drawn from 8-bit images (parity, compare frames, images without a twin) and TC32
  infantry are lit as before, except that 8-bit infantry and SHP units with baked maps now take
  the same direction and shape the gain by their baked normals (gpu_material_maps.md section 12.3). [V]
- Memory: GPU none (the 64 MB page's alpha byte). CPU cache: 3 bytes per drawn pixel instead of
  2; the budget was raised from 16 to 24 MiB so about the same number of images fit (+8 MiB at
  most, only while the view draws true colour). Turret compose plane: +1 byte per compose pixel
  (at most 1 MiB). [V]

### 16.4 Side and height shading on buildings (no face map)

The face-map tool was set aside by the user; no face-map hook was added. On a building's pixels a
light's added share is scaled by two smooth factors (fs_worldlight.sc, WORLD and FLASH lists,
POINT and POOL lights only). [V]

- Which pixels: buildings are captured at record time with the occluder map
  (tactical.cpp `Gpu_Light_Update_Occluders`: active, not in limbo, not invisible, uncloaked,
  centre not fogged or shrouded) as footprint ranges across the screen (lat = (X - Y)/sqrt 2) and
  into it (dep = (X + Y)/sqrt 2), base and art height (200 x Height=), front-corner row and
  screen box (`GpuLight_Add_Building`). Per pixel the light pass takes the building whose lat
  and dep ranges hold the pixel's rebuilt position with the nearest front. [V]
- Applies to: every structure except walls (each wall piece is its own building, so a run of
  them would change shading piece by piece). Gates, SAM sites and other pads, domes, spires,
  bridge repair huts are in. Bridges themselves are overlays, not buildings: unaffected.
  Infantry, vehicles and aircraft standing on a building are marked pixels and never affected.
- Side: s = the pixel's position across the footprint (its screen column against the
  building's own centre and half width, -1..1) times the across-share of the light's direction
  to the building; factor 1 - `BLD_SIDE` (0.40) x g x s(1.5 - 0.5 s^2): near side up to 1.4 x,
  far side down to 0.6 x, never black. g = smoothstep(0.5, `BLD_SIDE_FAR` 1.5 half widths) of
  the light's horizontal distance, times its horizontal share (a light over or inside the
  footprint gives no side bias). The depth of a pixel inside the footprint is not used (it would
  need a roof/wall guess): a light straight in front of or behind a building gives no side bias.
- Height: hn = the pixel's screen row from the footprint's front base row (0) to the art height's
  top row (1); factor 1 + `BLD_HEIGHT` (0.40) x q x (0.5 - hn): base 1.2 x, top 0.8 x. q = 1 for
  lights at ground level, 0 for lights standing at three quarters of the building's height or
  more (smoothstep 0.25..1 of the source height over the art height).
- Seams: both factors come only from the screen column and row against the building's own
  numbers, so every sprite of it (body, overlays, damage frames, animations) sees one continuous
  field. The effect fades in over `BLD_ELEV_LO`..`BLD_ELEV_HI` (8..40 leptons) of elevation above
  the base (ground pixels in the box are untouched) and fades out over `BLD_EDGE_PX` (16 px) at
  the building's screen box (lat range + `BLD_MARGIN` 128 leptons, rows from 1.5 x the art span
  above the front base). No hard edge anywhere [V by reading; not seen]. Known gap: where two
  buildings' ranges overlap on screen, a pixel deep in the back of one may take the other
  (nearest-front rule); that pixel's factor then comes from the other building's field [A, rare].
- Average: both factors average 1 over a building (symmetric across, linear around the middle
  row), so a night base keeps about its overall level. Not exact: the visible pixels are not
  spread evenly over the footprint and height [E].
- Kept: a light-source building's own light stays at most a fifth on its body (applied before;
  with the height factor at most 0.24 at the base); tower discs are left out (they light only
  the ground and the foot of things); flares, Tiberium (objects only) left out. No light: no
  change. [V]

### 16.5 Values (gpulight.h GpuLightLook)

| value | | meaning |
|---|---|---|
| SHADOW_TOWER_LAMP_Z | 430 leptons | tower lamp above its centre (beam-line origin, blight.cpp) |
| CAST_LIGHTS | 2 | lights a unit casts from |
| CAST_MIN / CAST_FULL | 0.03 / 0.15 | light at the unit for no / full shadow |
| CAST_DEPTH | 0.85 | share of the light a full unit shadow removes |
| CAST_MAX_LEN | 768 leptons | longest unit shadow (fades over the last 40%) |
| CAST_OWN_RADIUS | 160 leptons | sources this close are the unit's own lamps |
| CAST_SOFT_PX / CAST_SOFT_GROW | 1.25 px / 0.008 px per lepton | outline blur and its growth |
| CAST_INF_RADIUS / CAST_INF_HEIGHT / CAST_INF_SOFT | 30 / 140 leptons / 0.35 | infantry ellipse |
| CAST_FOG_STEP | 128 leptons | fog / shroud test spacing |
| CAST_MAX / CAST_MAX_PER_TILE | 1024 / 32 | caster limits |
| DIR_WRAP / DIR_FLOOR / DIR_PEAK / DIR_STRENGTH | 0.5 / 0.55 / 1.75 / 1.0 | vehicle facing |
| BLD_SIDE / BLD_SIDE_FAR | 0.40 / 1.5 half widths | building side bias |
| BLD_HEIGHT | 0.40 | building base 1.2 x, top 0.8 x |
| BLD_ELEV_LO / BLD_ELEV_HI | 8 / 40 leptons | fade-in above the base |
| BLD_EDGE_PX / BLD_MARGIN | 16 px / 128 leptons | fade-out at the box, box margin |
| BLD_MAX / BLD_MAX_PER_TILE | 512 / 16 | building limits |

### 16.6 Cost [E, nothing measured]

- View off: none (flag tests only). No light in view: nothing on the GPU for any item (no tiles,
  no draws); CPU only the building capture loop that the occluder update already runs.
- Tower shadows: per pool pixel 1..12 bilinear reads of the 512 KB occluder map, two discs a
  tower: well under 0.05 ms for a handful of towers.
- Unit shadows: CPU per drawn unit and castable light up to 21 map lookups (fog cut) and one
  structure test: about 0.05 to 0.15 ms with 200 lit units. GPU: in tiles that hold casters, one
  entry read per caster plus, per caster of a light that reaches the pixel, four data reads and
  five atlas reads: with a lit tenth of the 4K view and a few casters a tile, about 0.2 to 0.4 ms.
- Vehicle facing: CPU 36..244 normals rotated per voxel section render (cache misses only);
  GPU one more data read per lit voxel pixel: under 0.05 ms. Memory as in 16.3.
- Building side and height: per lit pixel in tiles with buildings, 1 to 16 entry and range reads
  to find the building (typically 2 to 4), three record reads, a few dozen ALU per light: about
  0.2 to 0.5 ms with a lit night base at 4K.
- Data texture: unchanged size (4 MB); more of its rows are used (buildings 4 texels each,
  casters 4 texels each, plus their tile entries).

### 16.7 Files

code/gpulight.h, code/gpulight.cpp, code/shaders/fs_worldlight.sc, code/tactical.cpp,
code/gpusprite.h, code/gpusprite.cpp, code/shaders/fs_gpusprite.sc, code/voxtc.h, code/voxlib.cpp,
code/voxdrsys.h, code/voxdrsys.cpp, code/stbuffer.h, code/stbuffer.cpp, code/techno.cpp. No new
views (bgfxbackend.cpp untouched), no new shaders, no INI keys.

### 16.8 What remains

- A by-eye check of all four items at night and a BENCH measurement with the view on.
- Unit shadows: no shadow from FLASH lights (muzzle flashes, explosions), from more than two
  lights per unit, or on unit pixels (a unit in another's shadow is still lit by the per-object
  light); the fog cut is sampled per cell, not per pixel.
- Vehicle facing: only voxel images drawn from their true-colour twin; parity frames, 8-bit
  fallbacks and TC32 infantry keep the flat object gain.
- Buildings: no front/back split inside a footprint (depth would need a roof/wall guess); walls
  are left out; the nearest-front rule can mix up two buildings that overlap on screen.

## 17. Structure lamps on empty ground (2026-11-15; built, never run)

Report: "Building blinking lights still render off structure, seems like a map offset", GPU
view at night, a Nod base: white lamp flares on open ground with no building near, while other
buildings' lamps sit right. Tags as above.

### 17.1 What was checked and found right [V]

One lamp traced end to end (section 3.5, placement): detection on the frame that is drawn, as an
offset from the canvas centre; screen point from the building's (or the overlay anim's)
`Coord_To_Pixel(Render_Coord())`, the same call the draw uses, so map origin, scroll
(TacPixelX/Y), the local-area border and the cell height enter once, as for the sprite; view
pixels on both sides of the shader; the depth test only hides. The gather reads TacPixelX/Y and
TacticalRect at the same moment it hands the view to GpuLight_Begin_Frame. Off-screen lamps are dropped (16 px margin), never
clamped into view. Water glints (sky glints in fs_gputerrain.sc, light glints in fs_worldlight.sc)
need the terrain's water mark, which only LAND_WATER cells write, and flares (kind 3) never glint:
not the sparkles.

### 17.2 Cause 1: lamps of structures the player is not shown [V code; A that it is the picture]

The structure loop of the gather emitted the light pool and the lamps of every powered,
unshrouded, unfogged structure, without the draw's visibility test. `BuildingClass::Render` and
`Draw_Objects` leave out a structure whose `Visual_Character()` is VISUAL_HIDDEN: an enemy (not
allied) structure cloaked by a Nod stealth generator, or an invisible type of another house. So
inside an enemy stealth field the buildings were not drawn, but their lamps were: flares (body
lamps with the streak, blinker overlays) on the empty ground where each hidden building stands,
scattered as the buildings are; the buildings outside the field drawn with their lamps right.
That is also a cloak leak. Fix (GPU view only, `_GpuLights`): a structure that is not `IsDown`
or is VISUAL_HIDDEN (with `MainWindow && !Debug_Map`, as the draw) gives no light pool, no lamps;
a hidden light tower gives no pool. The CPU path (view off) is unchanged by rule and still has the
same leak (its lamps and glows of hidden structures); fixing it there changes view-off pixels and
needs the user's go-ahead.

### 17.3 Cause 2: stale lamp cache after shape memory is reused [V code; not tied to the picture]

structlights.cpp cached lamps (and the CPU's structure masks) by shape address and frame,
forever. Shape memory is released while the game runs: the theater mixfile cache is deleted and
recached on a theater change (init.cpp), demand-loaded anim art is deleted after playing
(AnimTypeClass::Free_Image) and buildup art after use (Free_Buildup_Data). A shape later loaded
at the same address got the old shape's lamps, at the old art's places. Each entry now keeps a
fingerprint (frame count, canvas size, frame rectangle, FNV hash of the frame's first RLE line or
first 64 pixels) and is rescanned when it no longer matches. Whenever the cache was right the
result is identical (view off included); it changes only what was wrong.

### 17.4 Log line

Every 256th GPU light frame: `[GPULIGHT_LAMPS] flares=n hidden_structures=n view=x,y` and up to six
lamps `TYPE cell=x,y body|overlay lamp=dx,dy off=sx,sy px=x,y` (art offset from the canvas
centre, offset from the building's Render_Coord pixel, view pixel). If flares still sit on empty
ground with `hidden_structures=0`, the cause is elsewhere and the line names the building.

### 17.5 Not changed / remains

- The CPU path's leak (17.2). Light posts and similar small lamp structures are real lamps on
  thin art and stay (a lamp on a dark pole at night can look like a lamp on open ground).
- Overlay anims waiting on their start delay (`AnimClass::Delay`, not drawn) still give lamps at
  the right place.
- Files: code/tactical.cpp (structure loop, tower loop, log), code/structlights.cpp (cache).

## Structure lights during low power, EMP and switch-off (2026-11-15)

Structure glow, lamp flares and the blinking light overlays go dark when `BuildingClass::Lights_Dark()` is true: the building is switched off, stunned (EMP), dead, or a power consumer (`Drain > 0`) whose house has `Power_Fraction() < 1`. This does not depend on the rules `Powered=` key, so helipads and refineries react as well. Power plants and civilian lamp posts stay lit.

Light posts (2026-11-20, a22-lights): a powered lamp type (`Powered=yes` with a `LightIntensity`, `Power=0`) also goes dark on low power, but only when a factory built it, that is a post a player or a base-building computer house placed from the sidebar. `TechnoClass::PurchasePrice` tells them apart: `FactoryClass::Set` writes the build cost there and nothing else does, so it is 0 for every map-placed structure (INGALITE, the coloured invisible lamps, posts of neutral, civilian and scripted houses). Those keep the original rule: dark only when switched off, stunned or destroyed. `PurchasePrice` is already saved and in the CRC, so no saved state was added.

In the tactical light pass the glow and flares ease out over half a second (a render-side map keyed by building, stepped by wall time, with flicker while ramping down) and ease back in on recovery. The old 40 percent floor is gone. The helipad beacon (`GAHPAD_A`, `NAHPAD_A`) and other blinkers are covered.

In the GPU world view (`GpuSprite_Skip_Cpu`), `AnimClass::Draw_It` skips a building overlay animation while its owner is dark, if `Structure_Overlay_Is_Light` finds a lamp in any frame of its shape (cached per shape). Machinery without lit pixels keeps playing. The hide is immediate, without the fade. Nothing in the simulation changes: anim lists, `Powered=` freezing and `Is_Powered_On()` are untouched. Body-frame lit pixels cannot be switched off without a second art variant.

## Structure light detection without a list (lights-1243, 2026-11-28; built, not run)

Every blinking light on a structure takes the same path: found in the art by `structlights.cpp`, emissive, a small coloured lamp light on the ground and neighbours, a flare, in step with the art's frames, with the existing power, damage, EMP, sold, construction, cloak and shroud gates. The rules are in `code/structlightrules.h` (pure logic, `tests/structlightrules`), the exceptions in `code/structlight_overrides.h`. The audit of every structure, with the light-by-light table, is `docs/_triage/progress-lights-1243.md`; the replay tools are `tools/lightscan/structure_light_survey.py` and `survey_to_md.py`.

What is a light in an overlay animation (and in a body):
- White and strongly coloured pixels (body and overlay), and the whole lamp block 240..255 (overlay only). Unchanged.
- House colour pixels that flash (new). A lamp painted in the owner's colour ramp (16 brightest .. 31 darkest) has no palette entry that says "light", so the old rules took the whole ramp as paint and found only the white sparks of such lights. `Flash_Masks` looks at the animation's loop instead: a position qualifies when something is drawn there in at least 60 percent of the frames (the light sits on its housing) and its ramp step swings by at least 4 steps, or the ramp pixel comes and goes; it is lit in the frames where it is at least half the swing brighter than its dark state, and its brightest step must reach 24 or brighter. A frame that would light more than 128 pixels is a shimmering surface (a dome, a painted crane) and lights none; a patch of flash pixels alone smaller than 3 pixels is noise; a patch is a lamp up to 120 pixels. The mask is per loop (`first .. last - 1` of the animation type), cached per shape and loop, and feeds the same lamp patches, kinds (pulse, blink, chase), fixed flare sites and loop light as the other pixels, so the light blinks with the art's own frames.
- The lamp takes the owner's colour by the share of its lit pixels that are house colour (`StructureLamp::House`, mixed in `throw_lamp` with the house `RemapColorRGB`); white and lamp block lights keep their own colour.
- Exceptions (`structlight_overrides.h`): `StructureGlowOverlays` (NTPYRA_A and _AD: chevrons on dark ramp steps only, 25..31, which the flash test's bright end never reaches); `StructureNoFlashOverlays` (animations whose house colour pixels change but are paint, shimmer or machinery: GADEPT_C1, C2, D, DD, GATECH_A, AD, GAPILE_CD, GACNST_D; their white and lamp block pixels still count).
- Frozen powered animations (`Powered=yes` art held still without power under the Definitive rules) give no lamp light whatever frame they froze on (`AnimClass::Is_Disabled`).
- A factory's `UnderDoorAnim` and `DoorAnim` are shapes the building draws itself while unloading, not animations; their lamps are thrown as flares for the frame being drawn. `DeployingAnim` (it stands in for the body) is not scanned.

Not covered: lamps painted into a body frame in house colour that never change (the Nod War Factory roof lamp covers, power plant rings) cannot be told from paint and stay unlit; `NAWEAP_A`, the Nod War Factory production light, is not an animation type in RULES, FIRESTRM, YRPARITY or ART.INI, so the game never plays it (a rules change, see the progress file).

### Crash and wreck objects

`Structure_Is_Crash_Asset` (types listed in `StructureCrashAssets`, plus the words CRASH, CRSH, WRECK, HULK, DEBRIS in the type or art name) skips the whole lamp pass of a structure in the tactical light pass: no lamp flares, lens glows, streaks, blooms or lamp lights, from the body, the baked glow clusters or any animation. The emissive art (STRUCT.MATP pixels, sprite glow) is unchanged, so crash art still glows at night. Fire and smoke on them are the ordinary fire animations (`ShaderFX::Flame_Anim`, `Tag_Fire_Anim`), which never went through the lamp pass. Types: CACRSH01..05, UFO, C_KODIAK, GAKODK.

## Headlights in storms

Vehicle and infantry headlights and taillights now come on in bad weather as well as at night. `IonStormClass::Render_Storm_Darkness()` (render-only, 0 to 1) is the largest of: an active ion storm (eased in and out over 3 game seconds), precipitation level divided by 700 (rain or blizzard), and the dust storm level. In `tactical.cpp` the lamp level input is `max(night, storm * 0.9)`, so light rain gives dim lamps and an ion storm, heavy rain or a dust storm gives full lamps at noon. Structure window lamps still follow the night level only. No new options; presentation only, no sim state read except the existing weather values.

## Silo Tiberium glow

Each silo (`IsSiloDamage` and `Capacity > 0`, so GASILO and any modded silo, no name test) throws a point light of the Tiberium it holds, from `Gpu_Light_Silos` in `tactical.cpp`, called in the light pass after the fire spill. Fill is that silo's own `Storage` over its `Capacity`, the same value that picks the dome animation frame; a silo at 2 percent or less gives no light. Position is the building centre, 160 leptons up. Reach is `1.2 + 1.3 x fill` cells. Strength is `SPILL_SILO (0.22) x (0.25 + 0.75 fill)^1.5 x (0.5 + 0.5 x (0.35 + 0.65 night))`, so it is visible by day and stronger at night. Colour is the stored types mixed by amount (green, blue, red as the Tiberium field lights). Cloaked, hidden, shrouded or fogged silos are skipped, and each light counts against `SPILL_MAX`. An EMP does not dim it. Constants are in `gpumaterial.h` (`SPILL_SILO*`). No new options; the art flare layer from the report was not added.

## Tiberium flora light (2026-11-20, ee22-flora)

In the GPU world view each Tiberium plant with crystals (Fona, BIGBLUE3, the mutated trees) adds to the Tiberium patch light and splats the field haze from its crystals, weighted like a Tiberium cell by its crystal pixels. Rule, weights and the crystals' own glow: gpu_foliage_veins.md section 4i.

## Light tower pool: one pool, the lamp's cone (2026-11-15; built, not run)

A light tower on raised ground showed two pools in the GPU world view. Two producers drew the
same lamp:

- the light pass's DISC lights (tactical.cpp tower loop) at the spot's XY on the ground under it
  (`Get_Height_GL`), the pale disc;
- the 1999 box ring (`BuildingLightClass::Draw_It` calling `SpotLightClass::Draw_It`, which in the
  GPU view records a `GPU_FX_MAP_SPOT` gain map). It was drawn at `Coord_To_Pixel(PositionCoord)`,
  and the spot's `PositionCoord.Z` is the tower's own height (`Init_Rotation_Arc` and the circle
  keep the owner's Z), so on a plateau it sat that many height rows above the true pool: the faint
  bluish patch (a multiplicative gain on blue water) at the cliff foot. The beam lines ended there
  too.

The spot itself circles `SpotlightLocationRadius` (rules.ini 1000 leptons, about four cells) from
the tower; that is simulation state and is unchanged. On a small island it is past the cliff edge.

Changes, all render-only:

- `BuildingLightClass::Draw_It` (blight.cpp) leaves out the box ring when the GPU world view's light
  pass runs this frame (`GpuSprite_Skip_Cpu && GpuSprite_Light_Frame()`, a new getter in
  gpusprite.cpp/.h). The ring stays in Classic, in Modern HD with the view off, and in the GPU
  view when the light pass is off. In light-pass frames the beam lines end at the ground (or
  unbroken bridge deck) under the spot, the disc's height, instead of the tower's height.
- The disc is now the cross-section of the lamp's cone (fs_worldlight.sc DISC; lamp = tower
  `Center_Coord()` + `SHADOW_TOWER_LAMP_Z` 430). A pixel at another height is projected along the
  ray from the lamp onto the disc's plane before the radius test. Raised ground the beam passes over
  is lit where the cone meets it (on terrain, water and wet pavement pixels the "foot only" cut is
  dropped inside the cone); ground below the pool past a drop is lit where the beam carries on, and
  the existing shadow trace from the lamp darkens what the high ground hides. Structure and object
  pixels keep the foot-only cut (no wash-out). Limits: pixels within 16 leptons of the lamp height or
  above, and pixels so far below the pool that the cone is over three times its width there, get
  nothing. Without a G-buffer (no material view) terrain pixels cannot be told from sprites and
  keep the old cut; with shadows off the old "well below the pool" cut stays.
- The disc's height includes an unbroken bridge deck over the spot.
- `Gpu_Light_Weight` (tactical.cpp, per-object light and unit shadows) uses the same cone for
  DISC: the object's own ground (deck when it stands on one) is projected from the lamp, and the
  foot cut is measured from that ground, so units on a plateau inside the cone are lit as units
  on the pool's level were.
- `Light_Rect` (gpulight.cpp) widens a disc's tile bounds to the cone between its lowest lit
  section and the lamp.

Vehicle headlight pools and structure lights were checked and are unchanged: both already place
their light at the ground height where it lands (`light_ground_z` marches the beam over the
terrain and reads the deck height on bridges; structure lights use `Get_Height_GL` at the centre).

## Light tower pool: only ground takes the cone (b19-spotlight-self-light; built, not run)

A user screenshot showed a light tower's body bright over its lower half while its pool lay about
four cells away. Reading the code: a light tower (GASPOT) has no `LightIntensity`, so it has no
cell tint and no structure glow; the material maps only scale the added weight of a light that is
already there (emissive is not shipped), so they cannot brighten a pixel; the only light that
reaches a structure body from a distant pool is the DISC cone. Its cone projection multiplies a
pixel's offset from the lamp by `(lamp height - pool height) / (lamp height - pixel height)`
(up to 5 and more at mid height), and a structure pixel decodes to a point displaced toward the
viewer by its 90 degree depth gradient, so at some height the displaced point projected into a
pool four cells away. Only the foot-only cut stopped that, and it was skipped for a pixel the
shader took for ground: the G-buffer's ground id, or the water or wet pavement world-alpha marks,
which stay under a sprite because the sprite pass writes no alpha. [V by reading, not run; which of
the two marks a given tower pixel carried was not observed.]

Screenshot check (review): the lit part is a thin slanted band on the tower's right face, about 25
rows above its foot, not in the GASPOT art. Its added light per channel (screen blend, 0.48, 0.47,
0.43) matches the pool's own on the ground (0.45, 0.48, 0.43), so the band is the pool's DISC
light. A band at one height on the face is the shape the cone projection gives. In a dry scene a
tower pixel with baked material data cannot pass as ground, so the likely route is the wet
pavement mark under the tower (wetness lingers after rain). Not observed in game.

Change (fs_worldlight.sc DISC): the cone and the cut-free lighting now apply only to ground. Ground
is the G-buffer's terrain id (its depth-key check already proves the terrain is the visible
surface, so no height test is applied to it). A water mark counts only where the G-buffer holds no
material data (water writes none; a structure with baked maps does) and the pixel stands no higher
than 24 leptons above the occluder map, the water glint's test. With a material view the wet
pavement mark is not used at all: real wet pavement already carries the terrain id, so the mark
only added sprites standing over it. The occluder map holds a structure's top on its own cells, so
a height test against it cannot reject the middle of a structure; an earlier draft of this fix
(within 192 leptons of the map) let a 3-level tower (GASPOT, top 600) pass from about 410 leptons
up at its cell's centre, and from about 110 up near its cell's edge where the bilinear map reads
about 300, to the lamp; it also dropped real terrain within half a cell of a cliff or structure from the cone.
Without a material view a mark still counts with the 24-lepton test (shadows on). Every other pixel, structures and objects including
the tower itself, takes the plain ground distance of its decoded position to the pool centre and
the existing height cut above the pool, so a tall thing beside a distant pool gets nothing and a
thing standing in the pool is lit as before. Without a material view the old behaviour (cone for all,
foot cut for all) stays. Unchanged: the single pool, the lamp head and flares (emissive, separate
light kind), the power, EMP and fog tests in the tower loop, units (per-object weight and
per-pixel vehicle light already measure from the unit's own ground), the CPU view.

Limits: a structure on a plateau the beam crosses is no longer lit at its foot by the cone; only by
the plain distance rule. Without a material view (no packs, or not a true-colour light frame) a
structure pixel over a water or wet pavement mark on its own cells still passes as ground, as
before this fix. A sprite with no baked data (true-colour art records, which the material pass
skips) over water is still taken for water.

## 18. Vehicles lit per pixel (option C, 2026-11-15; built, not run)

The user approved option C of the offline vehicle demo (`modernization/tools/voxeldemo/README.md`).
GPU voxel vehicles that write per-pixel depth (gpu_voxels.md section 10) are no longer lit per
object: the light pass lights each of their pixels from its own position and voxel normal. GPU
world view, light-pass frames in true colour only; everything else is as before.

**Which pixels.** A record goes to a "lit per pixel" batch (gpusprite.cpp `Emit_Record`,
`SpriteBatch::VoxLit`) when it is lit per object (marked), drawn from the GPU voxel page with
per-pixel depth (`p2.z = 2`: opaque, depth-testing, unwarped, `ZGRAD_90DEG`), carries no sprite
effect and is not tagged for the stealth shader, and the bake may use the material view
(`_VoxLitBake`: true colour, light frame, not a compare frame, the material framebuffer exists).
At submit the batch is lit per pixel only if the material view really runs (`mat_view`); if it
does not, the batch draws exactly as any opaque marked record (per-object gain, alpha 1).
Stealthed units are never in such a batch: a cloaked unit's voxels are not drawn on the GPU
voxel path (`_OpenCloakGroup`), a tagged record is excluded, translucent images have no
per-pixel depth, and stealthed units give no lights (the gather skips any stealth state).

**Sprite pass.** Colour pass (`u_spriteMat.z = 1`): the per-object gain and the direction-aware
gain (section 17) are skipped, so the pixel is the unlit colour, drawn unblended (state
`WRITE_RGB | WRITE_A`, depth as before) with world alpha `GpuLightLook::VOX_MARK` (204/255)
instead of 1. The colour is the very same value the blended opaque draw gave (`ONE,
INV_SRC_ALPHA` with alpha 1). Material view (now also run without material packs when such a
batch exists; then only those batches are drawn into it): G-buffer = (normal code 0..225, lift
high byte, lift low byte, material 5 x 32), the lift copied from the depth page, depth test
LEQUAL with the key the colour draw tested (mm22-zfight: the smaller of the stepped key and the
voxel's own; the world depth holds the own key or a nearer record's, gpu_voxels.md section 10).
Where a pixel shows only thanks to the stepped key, the depth holds the nearer record's key and
the position below lands up to that difference (about 6 rows by the Construction Yard's lip) in
front of the voxel's true row.

**Light pass** (fs_worldlight.sc, before any ground code; WORLD list only, see "Flashes" below).
A pixel with alpha VOX_MARK and material 5:

- Position: the depth key's ground row less `lift / 4 + GPU_VOXEL_DEPTH_NEAR` is the true z = 0
  row of the voxel's point (the key stands lift/4 + 2 rows nearer, section 3.1); the iso inverse
  of that row and the screen column gives x, y, the rows above it the height. The vehicle's
  ground ("foot") is that height less `0.75 x lift` rows.
- Per light of the tile, the per-object falloffs (tactical.cpp `Gpu_Light_Weight`) at that
  position: POINT sphere with its KZ; DISC the lamp's cone at the pixel's own point (at the foot
  until b44), times the foot share the
  per-object light used for a ground unit (1 - smoothstep(16, 56, 40) = 0.352, the same on every
  pixel: cutting by the pixel's own height lit only the lowest 6 pixel rows of a vehicle in a
  tower pool); POOL disc, behind-lamp, cut and above-beam terms.
  Lights with the shadow flag are traced from the pixel (section 9) instead of the per-object
  "structure on the line" test. Flares and lights flagged `GPU_LIGHT_NOT_UNITS` (the coloured
  spill of fires, Firestorm walls, laser fences, Tiberium patches and silos, which the per-object
  light never took) are left out. Unit shadows are not applied to these pixels (no self-shadow,
  no contact darkening).
- Direction: k = mix(DIR_FLOOR 0.55, DIR_PEAK 1.75, clamp((n . L + 0.5) / 1.5)), n the decoded
  225-level view-space normal, L the unit direction from the pixel to that light's source (POINT
  centre, tower lamp, headlight lamp), turned into the voxel view frame. No normal: k = 1.
- `keep = product (1 - min(a_max, rgb x w x k x VOX_GAIN))`, VOX_GAIN = 1.288 (the demo's
  calibration, `out/calibration.json`), target = `min(C x (1 + 2.0 x (1 - keep)), 1)` with C the
  unlit colour from the world target. The pass outputs the screen term `(target - C) / (1 - C)`,
  so the screen blend lands exactly on the target. No specular, no ambient darkening.
- A pixel with alpha VOX_MARK but another material lost its depth to a nearer depth-writing
  sprite (a structure in front); it is lit as world, not as a unit.

**Flashes.** The FLASH list (muzzle flashes, explosions; section 10) treats these pixels as any
unit pixel: mark 1, the old screen ellipse, the same energy as before. The per-object light never
took flashes, so the object gain does not apply to them, and the screen term above is a share of
C's headroom, not a light's own share: written as energy, a weak flash on a bright pixel
(C = 0.97, target 1) gave `-ln(1 - 0.999)` = 6.9, past `HDR_HOT`, so a single flash spilled to
white and bloomed on vehicles (review fix, 2026-11-15).

**Identity.** No light reaching a pixel: keep = 1, term 0, nothing drawn: the unlit vehicle is
the same pixel as before (the per-object gain was 0 there too). With lights the look changes by
design: per pixel falloff and direction instead of one gain per vehicle.

**Values.** gpulight.h `GpuLightLook::VOX_GAIN` 1.288, `VOX_OBJ_GAIN` 2.0 (= tactical.cpp
`GPU_LIGHT_OBJECT_GAIN`), `VOX_MARK` 204; DIR_WRAP/FLOOR/PEAK as section 17; gpusprite.h
`GPU_VOXEL_DEPTH_NEAR` 2 (moved from gpusprite.cpp). Uniform `u_wlVox[3]` (gpulight.cpp). No
options or INI keys.

**Limits.**

- Vehicles that cast unit shadows this frame (`GpuSprite_Set_Light_Casters`, a strong shadowing
  light near them) are drawn by the CPU voxel path, which has no per-pixel depth; they keep the
  per-object light. A vehicle can switch between the two looks as it drives into or out of such
  a light. Reading the outline from the voxel page would remove this; not done here.
- Aircraft, CPU-drawn vehicles, the bridge "fudge" halves, infantry: per object, as before.
- Anything drawn later without depth and without a mark over a vehicle pixel (smoke, an
  animation) is lit with that pixel's vehicle light; infantry over it overwrite the mark and keep
  their own per-object light.
- Lights from the floater's glow (shaderfx.cpp) reach vehicle pixels per pixel; whether the
  per-object light took them depended on draw order.
- Scene effects that changed the scene target before the WORLD list (cloak refraction, sonic
  waves) are not in C.

Files: code/gpulight.h (`GPU_LIGHT_NOT_UNITS`, VOX_* values), code/gpulight.cpp (`u_wlVox`),
code/gpusprite.h (`GPU_VOXEL_DEPTH_NEAR`), code/gpusprite.cpp (`SpriteBatch::VoxLit`,
`_VoxLitBake`, `Emit_Record`, `Bake_Records`, `GpuSprite_Submit`), code/tactical.cpp (spill and
silo lights flagged), code/shaders/fs_gpusprite.sc, code/shaders/fs_worldlight.sc (`Vox_Normal`,
`Vox_Keep`, the branch in `main`).

## Light tower pool: lights the ground it falls on (b37-tower-pool-mapping; built, not run)

A screenshot of a pool on rough, ridged ground near water showed a pale flat patch that hid the
ground's detail, a blocky outline, a separate bright cell-sized diamond above it, and no response to
the ridges. Causes found by reading (the picture is 239 x 154 px and was enlarged; nothing was run):

- Ridge pixels were not ground to the light pass. The terrain shader wrote the G-buffer ground id
  only for the cell diamonds; the extra images (the raised ridge parts of a tile, cliff faces) wrote
  zeros. Since b19 the DISC branch gives only pixels with the ground id the cone projection and the
  cut-free path, and judges every other pixel by plain distance plus the foot cut (56 leptons above
  the pool). On ridged ground the diamonds were lit through the cone while the ridge pixels on top
  of them were cut, so the pool broke along cell and ridge edges and a lone diamond (one cell, 48 px
  wide, about 27 px in the shot) stood lit with its ridged neighbours dark. Ridge pixels also got no
  normal shading, so the light did not follow them.
- The pool was a screen blend, dst + c (1 - dst), of a flat cream colour (0.25 to 0.41 per channel
  plus the hot inner disc): it lifts dark detail toward cream and halves contrast, the washed-out
  flat look.
- Checked and not the cause: Light_Rect and the 64 px tiles (the cone bound covers the lit section
  and the edges seen are cell diamonds, not tile squares); a second light (the lamp head is a small
  flare, the moving spot's gain map is not drawn while the light pass runs, the spot's dynamic light
  is rejected by Glow_Make).

Changes:

- fs_gputerrain.sc: extra images now write the ground id with the relief normal alone (no ramp
  term), so ridges and cliff faces count as terrain for every light, take the cone, and get the
  ground's normal, AO and spec shaping. Water and the no-G-buffer case are as before.
- fs_worldlight.sc `Pool_Add`: a tower pool's light is turned into the screen add that gives
  `c (1 + g a)` (a = pool colour x weight, c = the pixel's own colour read from the world target),
  with a soft shoulder from 0.8 so bright rock does not clip, mixed with the plain add by
  `POOL_MULT_SHARE`. Where the ground around the pixel is darker than `POOL_MULT_DARK_REF` the
  multiple grows (up to `POOL_MULT_DARK_MAX`) so a pool still shows on night ground; black ground
  (shroud) stays black. The reference is the mean luminance of the pixel and four taps 12 px left
  and right and 6 px up and down, floored at half the pixel's own luminance (review fix: the first
  version took the pixel's own luminance, which gave every pixel darker than 0.4, nearly all
  terrain, the same flat lift, so crevices rose as much as rock and the relief stayed flat).
  Applies to DISC lights in the WORLD list only; energy output uses the same add.
- gpulight.h `GpuLightLook::POOL_MULT_*` (share 0.75, gain 1.8, dark ref 0.4, dark max 4) and a
  `u_wlPool` uniform in gpulight.cpp.

Unchanged: the single pool, the tower not lighting its own base (the b19 ground test and foot cut for
non-ground pixels), power, EMP, fog and hidden gating, the shadow trace (still cell resolution, so a
step of two or more levels between the lamp and a pixel shades it), the CPU view.

Limits: not run. Tuned by estimate to match the old brightness on mid ground by day; night pools
are slightly dimmer than before. A sprite with no baked data standing in a pool is still judged by
distance and the foot cut. Pixels where a later sprite (overlay, Tiberium) overwrote the terrain
depth still fail the key test and are treated as objects.

## Light tower beam on buildings and objects (b44-tower-light-buildings; built, not run)

A screenshot showed a light tower beside a war factory and a radar with no light from the beam on
either building. Since b19 only ground took the tower's cone; everything else was judged by its
ground distance to the pool centre and cut 56 leptons above the pool, so a building beside a pool
got light only at its foot. The beam is now a light in three dimensions for every pixel the light
pass can place: lamp at the tower's centre + 430 (`SHADOW_TOWER_LAMP_Z`), cone from there to the
pool disc on the ground (the cone's cross-section there is the b37 disc). The ground path (terrain
id, water and wet pavement marks), its look and the single pool are unchanged.

**Position of a non-ground pixel** (fs_worldlight.sc DISC, computed once per pixel at the first
tower beam that needs it, material view on):

1. Undo the 90 degree depth gradient. Upright art keys each row a third of its height in rows
   nearer than its base (`ZGradients[ZGRAD_90DEG]`, 1 per 3 rows; the shared building z-shape
   BUILDNGZ.SHP falls 1/3 per row as well), so the plain decode stands 4/3 too high and toward the
   viewer. With G the decoded ground row, y the pixel row and hg the occluder map's height there
   (clamped to the decoded height): rows above the base u = G - y - hg x zpx, base row G - u/4,
   height hg + 3/4 u / zpx. The per-pixel vehicles use the same correction.
2. Footprint box. For a pixel with no material data or with structure data (id 0 or 2), the view
   ray through it (X - Y fixed by the column; X + Y and height tied by the row) is intersected
   with the footprint box (base height to base + art height, `200 x Height=`) of every building
   record of its tile. Of the boxes it meets, the hit nearest in X + Y to the point of step 1
   (taken with the box's own base height as hg, since the occluder map holds a structure's top on
   its cells), and no farther than `TOWER_BOX_GAP` (640) from it, wins. That hit is the pixel's point, and the
   face it lies on (+X, +Y or the roof) gives its normal. The building record now carries half the
   footprint's X extent (b3.w, gpulight.cpp `GpuLight_Add_Building`) so the box can be rebuilt.
   No hit: step 1's point and no box normal.

Quality, from the offline check below: on box-shaped art the box point is exact (0 leptons), also
when the keys come from the shared z-shape instead of an ideal wall gradient. On a round tank
inscribed in its 2 x 2 footprint the box point lies on the box in front of the true surface: median
42, 90th percentile 105, at most 144 leptons, along the view ray. Step 1 alone is exact for ideal
keys and 54 to 245 leptons off (median to 90th percentile) with keys modelled on the shared
z-shape, whose depth falls half as fast across a wall as a true wall's.

**Light.** Inside the cone (the same disc profile as the ground, from projecting the point along
the ray from the lamp onto the pool's plane; nothing past the lamp or more than twice the lamp's
height below the pool) the weight is:

- times `min(k^2, TOWER_NEAR_MAX)`, k = (lamp z - pool z) / (lamp z - point z): the inverse square
  of the point's distance from the lamp against the pool's along the same ray (1 on the pool's
  plane);
- times the facing, `TOWER_FACE_GAIN x cos` to the lamp, 0 on faces turned away. The normal is the
  box face's; without a box, the baked normal's; without either (art with no maps and no box) a
  flat `TOWER_FLAT_SHARE`, the plain distance and height test. A wall squarely facing a lamp about
  a thousand leptons away takes 0.92, a roof 0.39; the ground keeps 1. A pixel not on a box blends
  from this facing to the ground's share (1, or `Mat_Factor` with maps) over 56 to 16 leptons above
  the ground under it, so Tiberium, rubble, overlays and the foot of trees in the pool look as the
  b37 pool lit them;
- with baked maps (ids 2 to 4): times the baked normal's relief against a flat texel
  (`Mat_Factor`'s formula and strengths) on a box face, times AO, plus shine (spec times the wet or
  dry gain the other lights use, at most `SPEC_MAX`). The baked normal is turned from screen space
  into ground axes through the isometric basis of the sun shading (`u_wlVox[2]`, the view's up axis
  at 30 degrees: screen up = (0, -0.5, 0.866), toward the viewer = (0, 0.866, 0.5) in ground axes);
- times the existing shadow trace from the point to the lamp (clear radius: the tower's own);
- then `Pool_Add` as on the ground, so the light multiplies the surface's own colour.

The tower's own structure (a point within the clear radius of the lamp's XY: half the foundation
diagonal + 64) keeps the b19 rule, ground distance to the pool and the foot cut, so it is lit only
at its foot when the pool lies there. Without a material view nothing is told apart and the old
rule applies to every pixel, as since b19.

**Units.** The per-object light (tactical.cpp `Gpu_Light_Weight`) and per-pixel vehicles
(`Vox_Keep`) project the object's own point (centre + 40, or the voxel pixel's point) through the
cone instead of its foot, so the lit part of a unit follows the beam's height. Their foot share
(0.352) and the shadow-casting test (8 leptons above the ground) are unchanged.

**Values** (gpulight.h `GpuLightLook`, uniform `u_wlTower`): `TOWER_FACE_GAIN` 1.0,
`TOWER_FLAT_SHARE` 0.35, `TOWER_NEAR_MAX` 1.6 (1.0 since section 23), `TOWER_BOX_GAP` 640 (0 turns the body path off). No
options or INI keys. Since section 23, a point placed on a footprint box takes k from the real lamp, not from
the steepened apex of the i19 R1 round; points off the boxes keep the apex.
Since section 26, a structure pixel whose building is known from its depth key is placed on that building's body
box instead of the gated footprint box search, and the tower traces read the tower map.

**Cost** [E]: per non-ground pixel in a tile holding a tower pool, once: one occluder fetch and,
per building record of the tile (typically 2 to 4, at most 16), one entry and three record fetches
and about 25 ALU; per pool light about 40 ALU plus the shadow trace's 1 to 12 bilinear fetches,
which the ground already pays. A pool covers a few 64 px tiles; five towers in view at 4K cost well
under 0.05 ms. Nothing outside tiles with a tower pool. CPU: one uniform per submit and one more
float per building record. No new pass, texture or target.

**Offline check**: `modernization/tools/towercone/towercone.py` renders three made-up scenes with
the old and the new rule side by side, with ideal keys and with keys modelled on the shared z-shape
(`--wedge`): a building with its face just behind the pool, one beside the beam and one behind the
tower; a round tank between lamp and pool; a building in the pool whose right face turns away.
Images and numbers: `docs/_triage/evidence/towercone/`. Result: the face toward the tower is lit up
to where the cone's upper rim crosses it (92 leptons up on a face just behind the pool, about 1,030
leptons from the lamp; 208 up on a face nearer the lamp), the buildings beside and behind stay
dark, the face turned away stays dark (the old rule lit its foot), the tower is unlit, and the
tank's top, which the cone passes through, is lit.

**Limits.**

- Not run. The constants are estimates.
- Box assumption: art lower than its `Height=` box, setbacks, domes and towers narrower than the
  footprint are placed on the box in front of their true surface, so their lit patch sits a little
  higher and nearer the viewer than it should. Walls carry no record and use step 1, as do pixels
  of art standing above its box.
- Step 1 takes the height above the occluder map as upright art: flat sprites keyed as ground
  (overlays, Tiberium) come out right, a flat roof keyed upright does not.
- Shadow trace: cell resolution, and an occluder must stand `SHADOW_BIAS` (72) above the ray, so a
  narrow object, or a building the beam passes less than 72 above, casts nothing behind it. Units
  shade structure pixels only through their unit shadows (16.2), which use the plain decoded point.
- The other lights' material shaping keeps its 45 degree sprite basis.
- Step 1 needs the occluder map for the ground height (shadows on). With shadows off it takes the
  ground at height 0, so off-box things on raised ground are placed too far back and too low.

## Round of 2026-11-19 (i19-render-light; built, not run)

### Light tower pool tore apart over uneven ground (R1)

Recordings `light_tower_beam_1.mp4` and `_2.mp4` show the pool breaking into pieces as it sweeps: a
hard straight edge where it meets the shore, and a second patch split off and shifted along the
beam onto the next terrain level. Cause: the DISC cone was projected from the real lamp, 430
leptons above the tower, while the spot circles 1000 leptons out, so the cone met the ground at
about 23 degrees. Each terrain level (104 leptons) then moved the lit patch by about a quarter of
the distance to the tower, 240 to 320 leptons, the pool's whole radius. Structures and units in the
beam took the same projection, which is why a band lit at one height on a structure face.

Fix: the cone is projected from a steeper apex straight above the lamp, at the pool's height plus
`TOWER_CONE_STEEP` (2.0) times the lamp's ground distance to the pool (never below the lamp). At
1000 leptons a level now shifts the pool by about 52 leptons and a four-level cliff by about 200.
The shadow trace, the facing of structure faces and the "past the lamp" limits still use the real
lamp. The apex travels in texel 3.z of a DISC light (`GpuWorldLight::ConeZ`); the shader
(`fs_worldlight.sc` DISC, object, body and ground paths), `Gpu_Light_Weight` and `Light_Rect` all
use it.

### Light-cast shadows by day again, two per unit (R7, taken back by R7b on 2026-11-20)

The user, after playing 0.2.8: "Light (I.e shader source) cast unit shadows were actually completely
good, the issue is primarily sprites." The night gate is gone: unit shadows from lights cast at
full strength by day and night, from the `CAST_LIGHTS` 2 strongest lights, as in 0.2.7.
`Gpu_Light_Cast_Night` and `CAST_NIGHT_FROM` / `CAST_NIGHT_FULL` are removed. Structure rules
lights trace their full ground shadow again (`GpuWorldLight::ShadowOff` stays in the light record and
is always 0, so the shader's `mix(Shadow, 1, t3.w)` is the plain shadow). Maps authored as night
keep their light shadows, since nothing gates them now. Kept from R7: the infantry ellipse's soft
edge is capped at half its radius (`Caster_Occ`); before, the edge grew with distance against a
radius of about four pixels and spread a slim figure into a fan three times its width.

### Sprite sun shadows lifted off the feet (R7b)

The shadows in `sun_weird_shadows.png` are the sprites' own painted shadows, not shadows from
lights: each patch is exactly half the ground beside it (the `SHAPE_DARKEN` blit), and none lies
below the feet where the art puts it. Measured on E1 (Nod light infantry) and CYBORG, the patch is
the stock shadow frame (feet to 8 to 11 px down and 11 to 14 px right) drawn 14 px higher, so it
stands beside the body like a cape. Cause: `TechnoClass::Techno_Draw_Object` raises the shadow
14 px when `IsInTransport` is set, which the original game sets only on a unit hanging under a
carryall. This project's support power transports (super.cpp), Drop mode and Horde dropships
(gamemode.cpp) set the flag on their passengers, and the exits they use (a ground transport's
unload in unit.cpp, `AircraftClass::Paradrop_Cargo`) never clear it, so every unit they deliver
keeps it. Vehicles are hit the same way: `UnitClass::Draw_It` draws the body 14 px lower and the
hover downwash is left out. Fix (drawing only): every one of those offsets now needs
`IsInTransport && IsInLimbo`; a carried unit is in limbo and drawn by its carrier, a delivered one
is on the map. Clearing the stale flag itself is simulation work (it is saved, and
`gamemode.cpp` reads it), left to the simulation lane.

Other sprite shadow points checked:
- Direction: stock infantry shadow frames fall down and right (centroid about +4.5, +4 px from the
  feet), buildings and voxels right and a little up. That is the original art; re-projecting it was
  tried and reverted (shadows.md) and is not done again.
- Length and shape: the stock frames, unchanged. The light-cast infantry ellipse keeps the R7 edge cap.

### Civilian cars at night (R8)

Unarmed units of a passive (civilian) house are left out of the night readability floor
(`TechnoClass::Apparent_Brightness`): their full-body paint held at 55 % of the authored ambient
against ground at about 37 % read as unlit. Their paint list (`Remap_Table`) dropped Magenta, Lime,
Orange, Purple and Burgandy for LightPurple, LightOrange, LightLime, Grey and Peach (11 entries, as
before). The list was read as ColorSchemes indices and so did not give these colours, and six of its
entries were flat schemes that ignore light; section 25 has the fix. The floor exemption was removed with it.

## 20. Time of day and weather look (m20-daylight, 2026-11-19; built, not run)

Design: `_triage/concept-daylight-weather.md` with its "User decisions". Items L1 to L7 of the intake of
2026-11-19. Shadows cast by lights are left exactly as they were, by day and by night (user correction).

### 20.1 The hour table (simulation, Definitive only)

`ion.cpp` `DAYLIGHT_ROWS`: 12 hours of light, sunrise 06:00, sunset 18:00, an hour of twilight each side.
Rows are linear between; Light and Tint feed the saved, CRC'd ambient and tints, the other columns are
render only.

| Hour | Light (permille) | Tint R/G/B | Sun colour | Sun strength | Shadow darkness | Sky fill | Shadow length |
|---|---|---|---|---|---|---|---|
| 00:00 to 04:30 | 400 | -18/-8/+18 | 0.88, 0.96, 1.16 | 0.50 | 0.25 | 0.70, 0.80, 1.00 | 1.00 |
| 05:00 | 500 | -10/-4/+10 | 0.95, 0.95, 1.08 | 0.55 | 0.28 | 0.75, 0.82, 1.00 | 1.00 |
| 06:00 | 700 | +14/+4/-10 | 1.15, 0.98, 0.78 | 0.80 | 0.35 | 0.80, 0.85, 1.00 | 1.30 |
| 07:30 | 880 | +8/+2/-6 | 1.08, 1.00, 0.88 | 0.95 | 0.45 | 0.85, 0.90, 1.00 | 1.15 |
| 09:00 to 15:00 | 1000 | 0/0/0 | 1.03, 1.00, 0.96 | 1.00 | 0.50 | 0.90, 0.95, 1.00 | 1.00 |
| 16:30 | 950 | +6/+2/-4 | 1.06, 1.00, 0.92 | 1.00 | 0.48 | 0.88, 0.92, 1.00 | 1.12 |
| 18:00 | 750 | +16/+4/-14 | 1.16, 0.97, 0.76 | 0.85 | 0.38 | 0.82, 0.84, 1.00 | 1.30 |
| 19:00 | 550 | +4/-3/+8 | 1.00, 0.90, 1.06 | 0.60 | 0.30 | 0.75, 0.78, 1.00 | 1.00 |
| 20:00 to 24:00 | 400 | -18/-8/+18 | moon as 00:00 | 0.50 | 0.25 | 0.70, 0.80, 1.00 | 1.00 |

Replace, not stack (`Weather_AI`, `Weather_Hourly`). While the day-night clock runs (Definitive rules,
`[Weather] DayNight` not `no`, a game started by 0.2.11 or later):

- Ambient = reference x hour light x weather light, at least 30 % of the reference. The reference is the
  map's `[Lighting] Ambient` raised to at least 0.85; `Level`, `Ground`, local lights and theatre stay
  the map's. A gameplay ion storm takes the ion modifier on this, not the map's `IonAmbient`, and the GPU
  ion tint grade is off.
- Tints = 100 + hour delta + weather nudge, quantised to 3 points. The map's own tint is not added.
  No trigger action sets the tint, so missions cannot change it.
- The map's own lighting picks the clock's start once, at the director's first tick (`Weather_Classify_Mood`):
  ambient 0.45 or darker, or blue at least 8 points over red with ambient under 0.75, starts at 21:00 (a
  bright map with a cool tint, as many snow maps are, is a day map); red at least 8 points over
  blue starts at 16:30; anything else starts at 07:00 to 10:00 hashed from the scenario name, as before.
  `[Weather] StartHour` still wins. This holds for campaign missions as for skirmish maps: a mission
  authored dark starts at 21:00, a warm one at 16:30.
- Scripted lighting (o20-sim, 2026-11-20). A trigger action "Set ambient light"
  (`TAction_SET_AMBIENT_LIGHT`, the only trigger that changes the lighting; "Set ambient step" and "Set
  ambient rate" only pace the stock fade, which the director replaces) is kept instead of being
  overwritten at the next step. `Weather_Script_Lighting` classifies the new ambient with the map's
  authored tint as above. When the clock already stands at an hour of that mood (day: light above 600
  before 16:00; dusk: light above 600 from 16:00; night: light 600 or less), the clock keeps its hour;
  otherwise it jumps to the mood's start hour (21:00, 16:30, or the map's hashed morning hour). From
  then the clock runs on from that hour, and the reference becomes trigger ambient x 1000 / that
  hour's light, so the director fades the ambient to the trigger's value (at most 4 points a 3 s step,
  as for weather) and the day goes on from it: a mission that drops the light to 0.30 at noon is at
  21:00 with reference 0.75, and reaches 0.75 at the next noon. The hour's tint follows the jump at the
  next step. Weather still darkens on top. A later trigger does the same again. `[Weather] StartHour`
  no longer holds once a trigger has fired.
- `DaylightLevel` (and `Sim_Darkness`, the night accuracy penalty) is (light - 400) / 600, so full night is
  20:00 to 04:30 and full day 09:00 to 15:00.

Weather modifiers (`Weather_Light_Permille`, `Weather_Hour_Tint`), with c = cloud cover over 700 (overcast = 1),
p = precipitation, i = ion, d = dust, all 0..1: light loss 0.12 c + 0.16 p + 0.06 i + 0.11 d (snow theatre
0.12 c + 0.08 p + 0.08 d), never below 0.6; tint nudge R -2c -2p -4i +6d, G -p -10i, B +3c +3p +13i -12d (snow
theatre R -3c -2d, B +5c +3d). Weather only darkens and cools; it never changes the hour.

Classic, CnCNet, `DayNight=no` and saves made before 0.2.11 keep the older curve stacked on the map's own
lighting. The light model and the chosen start travel in the `WEATHERSEED` save stream (7 values, was 5);
save format 0x000228. The scripted lighting (frame, hour, reference) adds three values (10); a 7-value
stream loads with none.

### 20.2 Sun and moon (render)

`Gpu_Sun_State` (tactical.cpp): with the hour table the sun colour is the table's, pulled toward the storm
colour by `Render_Storm_Darkness`, and its strength is the table's times the weather's (overcast 0.35, light
rain about 0.27, heavy rain 0.16, ion storm 0.13, dust 0.38, fog 0.20), times the existing Level term. The
direction never moves: it stays the voxel light, which the painted art agrees with (section 14.1 of
gpu_material_maps.md). Without the hour table the old code runs unchanged.

### 20.3 Painted shadows (render)

`GpuSprite_Set_Painted_Shadow` (gpusprite.cpp), set each frame from tactical.cpp; `fs_gpusprite.sc`, true
colour only (parity and compared frames unchanged).

- Darkness: the share a darkening blit removes, stock 0.5, now the hour's value times the weather's
  (overcast x0.45, light rain about x0.38, heavy rain x0.27, ion x0.22, dust x0.40, fog x0.30).
- Length: along the painted direction (41, -12) px normalised, never turned. A stretch s adds
  (s - 1) x 0.34 x the image width, at most 24 px: each shadow pixel is the first shadow texel found
  walking back from it toward the foot (9 taps), and the quad grows right and up by that length. Painted
  shadows begin at the object, so the near end stays put and only the far end moves. Cloud, dust and fog
  shorten the stretch back toward 1 (no sun to throw a long shadow).
- Limits: 8-bit images only (TC32 shadow frames keep their painted length); on a slope the longer part lands
  where a flat-ground silhouette would.

### 20.4 Atmosphere pass (render)

Kind 7 of `fs_worldfx_scene.sc`, one full-view quad drawn first in the scene list (gpupost.cpp
`GpuPost_Fx_Scene_Atmosphere`), before the grade, glows and interface. `Scene_At` applies the same function
to every other scene effect's fetch, so shimmers, waves and stealth drawn over it keep it. While it is on,
the scene copy is the whole view (one 4K blit a frame).

- Colour ramp (L3): the darkest tones (luminance under 0.3) are multiplied toward the hour's sky fill and the
  brightest (above 0.55) toward its sun colour, both relative to noon's and normalised to luma 1, at 25 % and
  20 %. At 09:00 to 15:00 it changes nothing. Hour table only.
- Desaturation by weather: 0.12 c + 0.16 p + 0.10 d (snow 0.06 p), at most 0.35, at least 0.25 x fog.
- Fog (render only, no sight effect): a veil toward (0.74, 0.76, 0.78) x hour light, 0.7 to 1.2 x the level
  in slow screen-space banks. Morning fog on one dawn in three (hash of the weather seed and the day's
  number), rising 04:00 to 05:30, gone 07:00 to 09:00, peak 0.24; `[Weather] Type=Fog` holds 0.30 all
  day (and is clear weather for the simulation). Rain over 0.25, dust and ion storms clear it.
- Ion storm interference (L6): bursts of 80 to 200 ms on each ion storm lightning flash and at random
  (22 % chance per 400 ms at full storm): bands of 3 rows shift up to 2 px, a 1 px colour split, 3 % static.
  None with Accessibility "Reduce flashes".

### 20.5 Haze (render)

Ambient haze uses the heat shimmer (kind 5) with its own budget (`MAX_HAZES` 160) and no depth test.

- Tiberium fields (L4): `ShaderFX::Tiberium_Cell`, one patch per 2 x 2 cells (the even corner cell), 1.2 cells
  across, 0.8 px wavering (1.2 px on fully grown crystal), 1.5 rad/s.
- Midday heat over sand (L5): `Draw_Heat_Haze`, a 96 px grid over the view, a patch on each sand or
  clear/sand blend cell (`GpuTerrain_Cell_Is_Sand`), 0.8 px at the top of the view to 1.3 px at the bottom.
  Heat = smoothstep 11:00 to 13:00 times (1 - smoothstep 15:00 to 16:30), less with cloud, none with rain,
  dust, ion, fog or in the snow theatre. Hour table only.

### 20.6 Cloud shadows and ground

- With the hour table the overcast cloud shadow and the fair-weather patches scale with daylight, so a
  moonlit field has none.
- Ground variation (L7): `TINT_BRIGHT` 0.06 to 0.09 and a second, broader noise layer at about 2,400 px
  (0.29 x the wave number, 0.6 x the swing) in `fs_gputerrain.sc`. The per-cell variant blend was left out.

### 20.7 Developer page

New groups (devoptions.h): Time of day look (`Daylight`: sun colour and strength by the hour, colour ramp,
painted shadow darkness and length), Fog and haze (`Haze`), Ion storm interference (`IonStorm`), Ground
variation (`GroundVariation`). Desaturation follows the existing Weather and fog group.

### 20.8 Left out

Metal radiance, the GPU lightning bolt, the ion cloud layer and violet dust rain (L6); the per-cell ground
variant blend (L7); fog thicker in low cells; the 3 % Tiberium field tint; the height-based terrain shading
(concept item 12). The Tiberium haze has no motion switch because Accessibility has none.

### 20.9 A map's own lighting under the clock (daylight model 2, campaign-1288, 2026-12-04)

Owner item G ("why not both") and item 37 (the clock jumped a few seconds into GDI 3). Every game started
by this build is model 2; saves of model 1 keep 20.1 as written. Code: `code/maplight.h` (pure, tested in
`tests/missionfixes`), `ion.cpp`.

- Neutral `[Lighting]` tint (strongest and weakest channel within 2 points): as in 20.1, except for triggers
  (below).
- Coloured tint: the map's `Ambient` and tint are the light of one hour, the anchor (`MapLight::Anchor_U`):
  red at least 8 over blue is an evening, 18:00 at ambient 0.45 or darker, else 16:30; ambient 0.45 or
  darker, or blue at least 8 over red under 0.75, is 21:00; anything else is the hashed 07:00 to 10:00.
  `[Weather] StartHour` wins. The clock starts at the anchor, computed from the scenario file's
  `[Lighting]` alone, so it is fixed before the first frame.
  - Ambient(h) = map ambient x light(h) / light(anchor), kept within [min(map, 0.28), max(map, 0.85)],
    times the weather's light.
  - Tint(h) = map tint x the hour table's colour ratio colour(h) / colour(anchor). The brightness part of
    the ratio applies in full; its colour part is scaled down so that at least half of the map's own colour,
    along its own direction, survives (`KEEP_UNDERTONE`). Quantised in 3-point steps around the map's tint,
    so the anchor hour in clear weather shows the map's tint exactly. Weather nudges are added as before.
  - Render only: the colour ramp and sun colour count from the anchor hour's sun and sky (so the anchor hour
    adds no colour of its own) and are scaled by the same share; the lamp lift aims at the map's tint.
  - GDI 1 (0.37, 145/125/100): anchor 18:00; 20:00 0.28 at 132/120/109; 09:00 0.49 at 133/122/110.
- A trigger "Set ambient light" never moves the clock: the trigger's ambient becomes the light of the hour
  the clock stands at (the anchor moves there), and the other hours follow by the ratio above. GDI 3
  ("Darken" at game time 5) now darkens at about 16:35 and stays in the evening.
- Save: the `WEATHERSEED` [Weather] stream grows from 10 to 15 values (anchor, authored ambient, authored
  tint). The count is read back, so no save stamp: a 10-value stream loads as model 1.

### 20.10 Moon phases (sky-1303, 2026-12-04; render only)

Owner: "Lunar cycle yes", picture only for now (the question whether it also moves the night accuracy penalty is
open). Code: `code/lunar.h` (pure, tested in `tests/lunar`), `ion.cpp`, `hud.cpp`.

- Eight phases, one a night. The night number counts the noons since frame 0, so the phase changes at noon; the
  first night's phase is hashed from the weather seed. Only under the hourly clock; without it nothing changes.
- Lit share (1 - cos)/2. At full night (scaled by the night level, so nothing by day): the world grade x0.75 at a
  new moon (300 of the table's 400 permille) to x1.20 at a full moon (480), with half the moon's colour; the moon
  key light (sun shading strength) x0.35 to x1.25; the moon colour from starlight blue (0.80, 0.91, 1.30) to silver
  (0.95, 0.98, 1.07) against the table's (0.88, 0.96, 1.16), on `Sun` and `SunRel`. The grade is drawn before
  glows and lights, so lamps keep their strength.
- `DaylightLookType::MoonLight` carries the lit share (1 without the clock) for the water's moon sparkle (wet-1300).
- Untouched: the saved ambient and tints, `Sim_Darkness`, the night accuracy penalty, the object night floor.
- HUD: the game clock's night glyph shows the phase; its tooltip names it (`MOON: FIRST QUARTER`).
- Bench: `ShotWx<n>=Env:Kind:Level:Hour:Mode:Moon` forces a phase.

## 21. Structures at night: lamp light, lamp bloom, night rim (r20-light, 2026-11-19; built, not run)

The user, with `_triage/intake-2026-11-19/building_illumination_night.png`: structures sat dark and flat at night,
their lamps were small dots with a faint halo, and the lit pools did not shape the buildings.

### 21.1 What a structure received before, and why it read flat

- Its own rules light (`LightIntensity`): a POINT on the ground at the structure, whose body above the ground keeps
  a fifth of it at most (section 3, `OwnRadius`), so the light never washes it out but also never shapes it.
- Its lamps (structlights.cpp: body frame, animation frames, extra clusters from the emissive map): FLARE records,
  a screen-space core (2 or 3 px) and halo (6 or 10 px). A flare lights no surface; it is an additive dot.
- Its emissive pixels: held at the unlit art colour, at most 12 % brighter (36 % on animation lamp frames), in the
  sprite pass (gpu_material_maps.md 13). No light leaves the window.
- Neighbours' lights: their ground POINT and the tower beam, shaped by the side and height factors (16.4) and the
  baked normals through a 45 degree basis (`Mat_Factor`). Neighbours' lamps add nothing (flares).
- The sun by night is the moon at half strength (gpu_material_maps.md 14.4): a ratio of 0.82 to 1.18 on a dark
  colour, close to invisible.

Nothing lit a building from a point on or near it: its light came from the ground under it, at a fifth.

### 21.2 Lamp light

Every lamp flare (body lamps, extra emissive clusters and animation lamps; tactical.cpp `throw_lamp`) also throws a
POINT light with the new flag `GPU_LIGHT_LAMP` (16): at most `LAMP_LIGHTS_PER_BUILDING` (6) a building, from
flares of strength `LAMP_MIN_STRENGTH` (0.08) or more, while the WORLD list is under three quarters full.

- Place: the lamp's view column gives X - Y; the lamp stands on the footprint's face toward the viewer at that
  column (X + Y = the front of the footprint), at the height its row gives above the base; art that rises above its
  `Height=` box puts the lamp on the roof. It stands `LAMP_FRONT` (48 leptons) in front of the face. It is computed
  every frame from the drawn frame, so an animated lamp (beacon, blinker, rotating lamp, radar and refinery lamps)
  moves its light with the animation.
- Colour: the lamp's colour x the flare's strength (which already holds the building's level, power, EMP, damage
  flicker and the night ramp) x `LAMP_GAIN` (0.85, body) or `LAMP_GAIN_BLINK` (1.6, animation lamps, whose strength
  carries the 0.45 overlay scale) x the Developer scale.
- Reach `LAMP_REACH` 420 leptons (body), `LAMP_REACH_BLINK` 340 (animation); a true sphere (`KZ` 1); shadows traced
  from the lamp with clear radius `LAMP_CLEAR` 72. The ground under and in front of the lamp takes a pool; the ground
  behind the building lies in its contact shadow.
- Own building (fs_worldlight.sc POINT; pixels whose building record has the footprint centre the light carries in
  texel 3): the light is taken in screen space, the frame the maps are baked in. Falloff `(1 - (d / R)^2)^2` over
  the screen distance d to the lamp, R = reach x 33.94/256 px; direction to a lamp standing `LAMP_STANDOFF` (0.30)
  x R off the surface; share mix(`LAMP_FLOOR` 0.25, `LAMP_PEAK` 1.35, wrap(N.L)) with N the baked normal (flat
  without maps), times `1 - LAMP_AO (0.6) x (1 - AO)`, plus `LAMP_EMISSIVE` (0.9) x emissive x (1 - (d / R)^2) on
  window and panel pixels. This replaces the generic POINT weight there, blended by the building record's own fade
  (elevation above the base, box edge), so the foot of the building and the ground in its box take the world-space
  pool. Its own body has no shadow trace (the single depth row cannot place a pixel on its faces).
- Neighbours and floodlights: the same light is an ordinary POINT on every other pixel, so a lamp rakes across a
  neighbour with the side and height factors, the baked normals and the shadow trace.
- Units in reach take it through the per-object light and may cast shadows from it (16.2), as from other lights.

### 21.3 Normals in the light pass use the isometric basis

`Mat_Factor` and the G-buffer decode turned a sprite's screen-space normal into ground axes with a 45 degree basis.
They now use the view's 30 degree elevation (`u_wlVox[2]`), the basis of the sun shading and the tower beam, so
every light, the sun and the tower agree on which way a texel faces. A flat texel still gives exactly 1.

### 21.4 Lamp bloom

Each lamp gets a third flare: radius `LAMP_BLOOM_RADIUS` (2.6) x its halo, strength `LAMP_BLOOM` (0.16) of the lamp
on animation lamps and `LAMP_BLOOM_BODY` (0.08) on body lamps, in the lamp's own colour, no streak. It has the
halo's `(1 - d)^3` falloff, so a lamp reads as a lit glass with a glow round it, and it blinks with the frame. The
emissive flare damp (gpu_material_maps.md 13.4) applies to it as to the halo. It does not go through the HDR energy
target (10.4 still holds for the WORLD list).

### 21.5 Night rim

In the sprite pass (fs_gpusprite.sc, sun block) a structure texel (material 2) adds the sun's colour (the moon's at
night) x `SUN_NIGHT_RIM` (0.10) x moon x (1 - n.z)^`SUN_NIGHT_RIM_POW` (1.5) x (0.6 + 0.4 x its upward tilt), less
the share a glowing pixel keeps for itself (`sun_share`). The baked silhouette dome tilts the outline, so this is a
thin cool line round each building, brighter along its top. Moon: `look.Moon` or the night level with the hour
table, else the sun state's moon. Zero by day; it needs Sun shading on.

### 21.6 Scaling and switches

Developer page, LIGHT AND SHADING group, row "Building lamp light" (`[Developer] BuildingLamps`, 0 to 200 %,
`DEVLOOK_BUILDING_LAMPS`) scales the lamp light, the bloom and the rim; 0 turns all three off. The lamps themselves
follow the existing rules ("Building lights at night" for the emissive clusters). Classic view, CPU path, compare
and parity frames are unchanged: everything sits in the `_GpuLights` branch of `throw_lamp`, the WORLD light pass
and the true-colour sun block.

### 21.7 Data: where the maps are coarse or missing

Measured on `C:\Westwood\SUN\MatMaps\STRUCT.MATP` (448 entries; first frame with data; "flat" = baked normal tilted
less than 0.10):

- No frame data: GAKODK_B, GAKODK_C, GTKODK_B, GTKODK_C, GAPAVE, GTPAVE, GAPILE_B, GTPILE_B, GASILO_B, GTSILO_B,
  NAHAND_B, NTHAND_B, OBL2_A.
- Flat walls: building bodies over 2,000 px average 59 % flat texels. Worst: NTPYRA 91 %, CITY22 81 %, CITY15 80 %,
  CORE 79 %, CITY16 79 %, GAFIRE 78 %, CITY01 78 %, NTMNTK and NAMNTK 76 to 78 %, CTARMR 77 %, CITY04 77 %. Bases:
  GACNST 58 %, GAPOWR 50 %, GARADR 63 %, GAWEAP 62 %, GAPLUG 63 %, NAPOWR 57 %, NARADR 67 %, NAHAND 66 %, NAWEAP
  64 %, NAREFN 52 %. The normals are inferred from luminance and the silhouette, so a large flat wall has one
  normal: the lamp light still falls off over it and the standoff shades it, but no face edge turns it.
- Large body frames with no emissive pixel: ABAN01 to ABAN12 (by rule), CORE, GAFIRE, GTFIRE, GAWEAP_1, GAWEAPBB,
  GTDEPTBB, GTPILE, MWARBB, NAGATE_A, NAGATE_B, NTGATE_A, NTGATE_B, NAHAND, NTHAND, NAPOWR, NAWEAPMK, NTWEAPMK,
  NTWEAPBB. The Nod power plant and Hand of Nod have lamps only where the palette scan finds them.
- Building animations (142 with data, 44 % flat): normal, AO and spec were inferred from the ANIM.PAL colours
  although the game draws them in the unit palette (gpu_material_maps.md 13.1, still open). That covers every beacon
  and lamp animation this section shades (GACNST_A and _C, GARADR_A, NARADR_A, NAREFN_A to _C, GAPOWR_A, NAAPWR_A
  and the rest). Lamp sprites of 400 px or fewer keep the first emissive rule.

What a re-bake needs (an open roadmap decision, not done here): `matbake.py` inferring the animations' normal, AO and
spec from the frame recoloured to the unit palette (the emissive path already does this, `anim_as_unit_palette`);
real geometry for flat walls (a face map, or height from the silhouette per building, so left and right walls get
distinct normals); frames for the 13 entries above; a decision on emissive for NAPOWR, NAHAND and the gates. It must
rebake buildings and anims together (`--only buildings,anims`) and keep the approved pack as a backup.

### 21.8 Cost [E, nothing measured]

GPU: a night base gains up to six lamp lights a building, of 340 to 420 leptons, so more tiles hold lights and each
lit pixel loops over a few more; with 30 buildings in view at 4K about 0.3 to 0.8 ms more. Bloom flares cover a few
dozen pixels each. Rim: a few ALU per structure pixel. CPU: a dozen float operations per lamp.

### 21.9 Left out

- The structure's own rules light keeps its one-fifth cap on its body (from the ground under it, at full strength it
  washed buildings out on 2026-11-15); the lamp light is what lights the body now.
- No per-face placement of a building's own pixels: on its own body the light is screen space (falloff and baked
  normal), not a world point on the true face.
- The emissive hold in the sprite pass is unchanged; windows glow more only within a lamp's reach.
- The material re-bake (21.7): listed, not done.
- Nothing was run: every statement about the picture is unverified on screen.

Files: code/gpulight.h (`GPU_LIGHT_LAMP`, `LAMP_*`), code/gpulight.cpp (`u_wlLamp`), code/shaders/fs_worldlight.sc
(lamp path, isometric basis), code/tactical.cpp (`throw_lamp`, `Gpu_Sun_State`), code/gpusprite.h and .cpp
(`GpuSunState::Rim`, `u_spriteSun[8].zw`), code/shaders/fs_gpusprite.sc (night rim), code/gpumaterial.h
(`SUN_NIGHT_RIM*`), code/devoptions.h and .cpp, code/shellsetup.cpp (`DEVLOOK_BUILDING_LAMPS`).

### 21.10 Lamp light lifts toward the daylight colour (t21-light, R12; built, not run)

The user, with `_triage/intake-2026-11-19/light_washout_1.png` and `_2.png`: at night structures, vehicles and
trees near lamps were flat white or yellow, civilian blocks and a GDI base lost all detail, and a red lamp
flooded its building.

Cause. Lamp light was a screen add, `C + S (1 - C)`, with S = 1 - product (1 - colour x w) over the lamps. S
does not depend on the hour, but C does: the clock draws the world at the hour's ambient against a reference
of at least 0.85, and lamps are at full strength from dusk on. On its own building one lamp's weight peaks at
`LAMP_PEAK` 1.35, so colour x `LAMP_GAIN` 0.85 x 1.35 = 1.15 is clamped to 1 before the blend: one white lamp
already turns every texel near it to 1.0, and two to six lamps overlapping (city blocks) do it over the whole
wall. Numbers for a wall texel with daylight colour 0.45 and a darker panel of 0.20, with a lamp at a tenth
of its reach (S = 0.93 with one lamp, 0.995 with two):

- Midnight: ambient 0.40 x reference; structures are drawn at the night floor, 0.55 of daylight (0.25 and
  0.11); after the add 0.95 and 0.94. That is 2.1 and 4.7 times their daylight colour, and the contrast
  between them falls from 0.25 to 0.01. A yellow lamp (1, 0.85, 0.45) does the same in red and green and
  leaves blue lower: flat yellow. A red lamp drives every red channel near it to 1.
- Dusk, 18:00: ambient 0.75; lamps at 0.92 of full strength (night level 0.42); drawn at 0.34 and 0.15, after
  the add 0.91 and 0.88. Also past daylight, but the gap is smaller because the picture is less dark.
- Units: the per-object gain `2.0 x S` makes colour x 3 near a lamp, 1.65 times a unit's daylight colour at
  midnight, clipped: yellow tanks. Trees take the screen add like structures.

Fix. Lamp lights (`GPU_LIGHT_LAMP`) on the WORLD list are combined apart, S_lamp = 1 - product (1 - a), and
multiply the colour drawn now, C, toward its daylight colour:

    C' = min(C x (1 + (H - 1) x min(S_lamp, LAMP_LIFT_MAX)), 1)

- H, the night headroom (`IonStormClass::Render_Night_Headroom`): reference ambient / ambient in force,
  1 .. 3, so 1 by day. Ground and terrain objects (trees; material ids 1 and 4) use it as is. Structures,
  pixels with no material and units use it with the night floor of `Night_Object_Brightness` (technos are
  drawn at no less than 0.55 of the reference x the night level). An emissive pixel, already held toward its
  art colour, uses 1 / max(1 / H, emissive).
- H is per channel: it is multiplied by the daylight tint over the tint the drawers apply now
  (`IonStormClass::Render_Night_Tint`, 0.5 .. 2; the hour table's tint is a percent multiplier, daylight 100,
  midnight 82 / 92 / 118, under a night ion storm blue up to about 131). Without it the moonlit blue channel
  of a structure at the cap reached 1.05 of its daylight value at midnight and 1.16 under a night ion storm;
  with it a channel drawn at a share d of its daylight value ends at most at 0.25 d + 0.75 of it, below
  daylight (midnight: ground red, green, blue 0.83, 0.84, 0.87; structures 0.86, 0.88, 0.91).
- `LAMP_LIFT_MAX` 0.75: the cap on the total lamp light at a pixel, at most three quarters of the way from the
  night colour to the daylight colour however many lamps overlap.
- Everything that shapes a lamp's weight is kept (falloff, baked normal, AO, emissive extra, shadow trace,
  unit shadows, the Developer scale "Building lamp light"), so the pools on the ground keep their soft
  `(1 - d^2)^2` edge. Bloom and flares are FLARE records and unchanged; other lights keep the screen add.
- Units: `Gpu_Light_Object` keeps lamp lights apart and adds `(H - 1) x min(S_lamp, LAMP_LIFT_MAX)` to the
  object gain; vehicles lit per pixel do the same in the light pass (`Vox_Keep` takes lamps or the rest).

The same texels after the fix. Midnight (H = 1.82 for structures, 2.5 for ground and trees): a lamp at full
cap gives x 1.61, so 0.25 and 0.11 become 0.40 and 0.18 against daylight 0.45 and 0.20; a tree or the ground
x 2.13, 0.85 of daylight. Dusk 18:00 (H = 1.33): x 1.25 at most, a small lift. Noon: H = 1, no lamp lift.
Coloured lamps lift each channel by their own share, so a yellow lamp warms a wall and a red lamp reddens its
building, each channel stopping at its daylight value.

What a night base and a city block look like after it: each building keeps its night level away from its
lamps and, within a lamp's reach, its walls brighten toward their daylight look with the lamp's tint,
fading softly with distance, house stripes and window detail readable; the most lit spots on a dense civilian
block are three quarters of the way to daylight, never white. The ground in front of lamps shows a soft lit
patch of its own daylight colour, not a white or yellow disc. Not run: unverified on screen.

Limits: H comes from the ambient alone; on high cells (the level light adds the same amount by day and night)
it overstates the headroom by up to about 15 %, which the 0.75 cap absorbs. Lamp lift is less visible on
dark textures than the old add was: a black surface stays black.

### 21.11 Steady, softer building lights (R13, 2026-11-20; built, not run)

The user's recording of a GDI base at night (`_triage/r13-building-light-diagnosis.md`) showed the Component
Towers flashing their whole body x1.35 at 5.5 Hz from a 1 to 6 px status dot, the Light Towers stepping
through three levels, the power plant ground pools jumping 16 % every 13 frames, and the Construction Yard
lit amber and blue in 2 to 4 px blocks. This round changes the lamp gather (`tactical.cpp`), the lamp scan
(`structlights.cpp`), the light pass (`fs_worldlight.sc`) and the look values (`gpulight.h`). Render only.

**Animation lamps by kind.** `Structure_Anim_Lamps(shape, first, last)` sums the overlay lamps over the
animation's loop (`Start + LoopStart .. Start + LoopEnd`, or the whole `Stages` without a loop), cached per
shape and range, and classifies it:

| Kind | Rule | Art in the recording | Light |
|---|---|---|---|
| Pulse | at most 8 lit pixels, and the largest lit frame at least twice the smallest | GACTWR_A (1, 6, 2 px) | none; flare as drawn, bloom 0.04 |
| Blink | dark in some frames, centre moves 4 px or less | GASPOT_A (3 px, 5 on, 3 off) | 0.70 + 0.30 x envelope; envelope eases to the frame, 60 ms up, 150 ms down |
| Chase | centre moves more than 4 px over the loop, or lit throughout | GACNST_C, GAPOWR_A | one light at the loop's mean place and colour, 0.85 + 0.15 x the frame's lit share |

The plan's alternative pulse test (a lamp sprite of 64 px or fewer) is not used: GASPOT_A is a 3 px sprite
and would have lost its beacon. An animation lamp's strength is its size, `clamp(lit pixels / 12, 0.15, 1)`
(the loop's mean for its light); body lamps keep their rank weight. The flares keep following the drawn
frame, so dots still blink and chase in the art; only the light they throw changed.

**Damage.** The yellow-health lamp flicker (3-frame hash, 0.55 .. 1) is a smooth 1.5 Hz value noise on the
render clock, 0.80 .. 1; the lights-out fade's 0.65 .. 1 uses the same noise. Which lamps of a red-health
building are out is keyed by the lamp's place, not its order. The classic CPU view keeps its flare weights and
the 3-frame flicker.

**Stable lamp lights.** A lamp light stands at a fixed place (animation lights at their loop's mean). Each
building's candidates are sorted by their steady strength, then by place, and the strongest
`LAMP_LIGHTS_PER_BUILDING` (2) are kept. Their summed strength follows its target with a 100 ms exponential
(`LAMP_SMOOTH`, keyed by building like the lights-out fade). The list share is fixed once before the first
building (`GPU_LIGHT_MAX x 3/4` for lamp and key lights, half for glow lamps) instead of being tested against
the running count.

**One key light per building.** Lamp lights (`GPU_LIGHT_LAMP`) now light the ground, units and trees only;
on a building's body pixels their weight is multiplied by `1 - body share`. After the building loop each
visible building gets a key light (`GPU_LIGHT_LAMP_KEY`, also `NOT_UNITS`): every lamp light within 2 cells
of its footprint, weighted `1 - smoothstep(distance / 2 cells)`, summed in colour (each channel at most 1) and
placed at the weighted centre. Its reach is 1.5 x the footprint diagonal (384 .. 768 leptons), and at least far
enough to bin every tile of the body. Only that building takes it, in screen space as the own-lamp path did:
`fill + (1 - fill) x (1 - q)^2 x mix(LAMP_FLOOR, LAMP_PEAK, wrap(N.L))`, `LAMP_FILL` 0.35. A building with no
lamp of its own but lamps beside it (the gate between two towers) is lit from their side in their mixed tone.
The rules light (`LightIntensity`) is not folded into the key; it keeps its own path.

**Smooth light on a body.**
- N is the G-buffer normal averaged over a 3 x 3 tap grid 2 texels apart (a 5 x 5 box), structure texels only,
  computed once per pixel.
- `LAMP_FLOOR` 0.25 to 0.55, `LAMP_PEAK` 1.35 to 1.10: neighbouring texels differ at most 2:1 (was 5.4:1).
  `LAMP_AO` 0.6 to 0.3.
- The body share is the building's screen box fade times 1 on structure-material pixels (every sprite of the
  building, overlays included), so it no longer follows each sprite's depth row. Without material maps it
  falls back to the elevation test.
- Lamp lights at a pixel are summed and capped softly, `S' = cap x (1 - exp(-S / cap))`, instead of
  `min(1 - product(1 - clamp(a)), cap)`: no flat plateau with sharp holes. The lift toward the daylight colour
  (21.10) is unchanged, so a lamp still never lifts a surface past its daylight colour.

**Softer.** `LAMP_GAIN` 0.85 to 0.55, `LAMP_GAIN_BLINK` 1.6 to 0.70, `LAMP_LIFT_MAX` 0.75 to 0.50 (midnight
structure lift at most about x1.41, ground about x1.75), `LAMP_BLOOM` 0.16 to 0.08, `LAMP_BLOOM_BODY` 0.08 to
0.05. The Developer row "Building lamp light" (`BuildingLamps`) still scales all of it; 100 % is the new
baseline.

**Uniforms.** `u_wlLamp[1].w` carries `LAMP_FILL`, `u_wlLamp[2].w` `LAMP_NORMAL_STEP`.

**Cost [E].** One extra light per lit building (key), fewer lamp lights (2 per building instead of 6), nine
G-buffer reads per structure pixel under a key light.

**Left out.** The quarter-resolution lightmap (plan step 4, optional). The building emissive glow's own damage
flicker in the sprite pass (`tactical.cpp` building glow level, 3-frame hash) is unchanged. Vehicles lit per pixel
keep the hard cap on lamp light. Not run: none of the targets (Component Tower body steps under 2 %, Light
Tower under 6 %) is measured.

### 21.12 Construction Yard roof chase on snow, animation lamp log (a22-lights, R3, 2026-11-20; built, not run)

**Cause.** An offline replica of `Structure_Lamps` and `Structure_Anim_Lamps` on the extracted art, with the unit
palette `init.cpp` loads per theatre (UNITTEM.PAL temperate, UNITSNO.PAL snow), gives:

- GACNST_A and GACNST_B: one lit pixel in every loop frame, so a pulse by the 2-pixel rule (21.11 review fix). They
  are status dots and stay pulses.
- GACNST_C, the amber roof chase: in temperate (GTCNST_C) 21 to 30 lit pixels a frame, centre moving 13.8 px, a
  chase that throws light. In snow (GACNST_C) none. Each amber dot (indices 246 and 248, pure yellow and orange) sits
  on snow-white roof paint and house-colour stripes, so the paint around it measures 0.63 to 0.80 of the dot's
  brightness against the 0.62 limit, and the ring test drops every dot.

**Fix (overlay scans only).** A patch of 3 pixels or more that fails the brightness ring test is still a lamp when its colour is pure
(saturation `1 - min/max` at least 0.9), the non-house-colour paint around it is grey or white (mean saturation 0.3
or less), and the ring is at most 0.85 of its brightness. House-colour pixels (16..31) do not count toward the ring's
saturation, since they are remapped when drawn. Single pixels and pairs are left out (review, same day): without that limit a stray pure-colour pixel turned the damaged Waste Facility loop (NAWAST_BD) from a status pulse into a chase. Body-frame scans are unchanged. Over every building animation
(every frame, both palettes) the only frames whose lamps change are in GACNST_C and the yard's buildup GACNSTMK, and the only changes of kind are GACNST_C and its damaged loop GACNST_CD on snow, none to chase. The yard on snow now
has the same steady chase light as on temperate: one light at the loop's mean place, 0.85 + 0.15 x the frame's lit
share (20 to 30 of 30 px, so 0.95 to 1 before the 100 ms smoothing).

**Log.** With the GPU world view, the first time a building type's animation is gathered the debug log gets one
line, `[GPULIGHT_ANIMLAMP] GACNST GACNST_C frames=0..13 kind=chase lit=14 dark=0 px=20..30 move=16.0 light=yes`
(`Structure_Anim_Lamps_Log`, once per type, animation and result for the session, never per frame; a later map
in another theatre logs again when its art is classed differently).

## 22. Unit headlights start at the lamp (y21-headlights, R15, 2026-11-20; built, not run)

User report: the Wolverine's lamp is on top of its head, yet its light looked as if it came out of the ground,
and the same on many models; the Titan's lamp is on its turret. GPU light pass only; the classic CPU view and
the screen-glow fallback are unchanged (every change below is behind `_GpuLights`).

**Fault, in code terms.** `tactical.cpp` `light_object` placed every headlight from the unit's centre along the
hull facing (`PrimaryFacing`): the lamp "dots" were ground points at the nose (`Move_Coord(center, forward,
HeadFwd)`, Z the ground), so `Gpu_Light_Ground` made POINT lights at ground level; the beam's lamp was a fixed 90
leptons up (70 for infantry) for every model; the near pool's disc (centre `Pool1Dist`, reach `Pool1Reach`)
reached back to the nose, cut only by "nothing behind the lamp" at the nose. So the brightest light sat on the
ground under the front of the unit whatever the lamp's real height, and nothing turned with a turret.

**Lamp place.** `code/vehiclelamps_data.h`, generated by `modernization/tools/lightscan/scan_lamps.py` from the
art (deterministic, rerun after art changes), gives per type forward, side, height, turret pivot and flags:
- Voxels: lamp voxels are colours 32-34 (white) and 176-180 (pale yellow) of the voxel palette in the front
  quarter of the body, placed by the section bounds and HVA frame 0, one model unit = 7.54 leptons (one view
  pixel across). Two clusters either side of the centre line are a pair (side = half the spacing). If the body
  has none, the turret is tried (then the lamp turns with it). No match: height = 0.6 x the model's top.
- SHP walkers, solved through the isometric projection. Facing order checked against the Wolverine's muzzle
  flashes (forward 50, side 8, height 84 leptons).
  - Titan: two white lamps (UNITTEM.PAL 34-43 and 64-66) on the front of its turret, visible in 10 of the 32
    turret frames (`frame = 120 + (dir32 + 4) % 32`, as `unit.cpp` draws them). A grid fit of a pair gives
    forward 78, half spacing 39, height 154.
  - Wolverine: no lamp is drawn. The orange highlight (185-189) on its head stands for one, the centroid per
    facing solved by least squares for one point: forward 12, side 19, height 161 (the head). The same colour
    on its feet is left out.
- Infantry: 0.85 x the standing sprite's height.
- A type in neither table: voxel model bounds at run time (`Headlamp_Place`), else the old 90 / 70.
- Art keys (any ruleset, read once per type from `ArtINI`, which holds `YRPARITY.INI`):
  `HeadlightOffset=forward,side,height` and `HeadlightOnTurret=yes|no`, under the image or the ID (ID wins).
  Forward and side are held to +-1024 leptons and height to 0-1024; a value that is not three numbers is
  ignored.

**Beam.** Light pass: the beam starts at the lamp's ground point (side offset for a single lamp, centre of a
pair), along the turret's facing (`SecondaryFacing`) for turret lamps, from `lamp height` above the ground. Pool
distances from the lamp are the old ones from the nose times `k = clamp(height / 90 (70), 1, 3)`
(`HEADLAMP_SCALE_MAX`), reaches times sqrt(k); the slope follows (height over the far pool distance), so the
march over rising ground, drops and structures works as before. Pools light nothing nearer the lamp than
`height x HEADLAMP_START_PER_HEIGHT` (1.0), at least `HEADLAMP_START_MIN` (48, so the 48-lepton soft edge never
reaches behind the lamp): new `GpuWorldLight::Start`, carried in texel 3.w of a POOL (pools
never used their clear radius, so their shadows now trace with clear radius 0, as before in effect). The lamp
dots are POINT lights at the lamp's height: they light the unit and what is near the lamp, not the ground below.
Low lamps (k = 1) keep their old reach; the only change for them is where the beam starts.

**Turret.** Defaults (open to change by the user): the beam turns with the turret only where the lamp is on the
turret in the art (the Titan); other turreted units follow the hull.

**Limits.** Walk bob and HVA animation after frame 0 are not followed (one point per type). The SHP canvas
centre is taken as the ground point. The cache is per type for the session (an entry is rebuilt when its
address comes back under another type name); a mode overlay that changes the art keys between matches is read
at the first use only. The Core Defender's lamp (3 facings) and the Mobile Sensor
Array's (yellow parts) are the least certain finds; set them with the art keys if they look wrong.

## 23. Fixed lamp flares, light posts from their panels, bibs as ground (d22, 2026-11-20; built, not run)

User report on 0.2.19: "still has visual glitches, like some oddly scrolling dots or the way projector lights can
map onto buildings". On the light post in the same screenshot, the user said it "should also be projecting from its light
panels, not just be a colored ground mass. Blending mode should be more of an overlay." Diagnoses:
`_triage/d22-light-dots-diagnosis.md`, `_triage/d22-light-projector-diagnosis.md`. GPU light pass only; the
classic CPU view and the screen-glow fallback are unchanged. Render only.

### 23.1 Animation flares stay in place

**Cause.** The dots are the GDI Construction Yard's roof lights (GTCNST with its chase overlay GTCNST_C), not the
Hand of Nod. The roof has seven 5-pixel lamps 8.94 px apart. `Structure_Lamps` merges patches within
`MERGE_DISTANCE` (9 px) greedily, so each flare sits between two lamps. When a chase frame dims one lamp, the
pairing shifts and the overlay flares jump to new midpoints ((24,3), (16,7), (8,11), (0,15) ...), 4 px at a
time along the roof. The 0.2.18 rule kept the light steady, but the flares followed the frame.

**Fix.** `Structure_Anim_Lamp_Sites(shape, first, last)` (structlights.cpp, cached per shape and range) takes the
lamps of the loop's most lit frame as the sites. Per frame, each lit pixel counts for the nearest site within
the merge distance. In the GPU view the animation's flares are thrown at the sites. Each takes that frame's
count as its size (`Pixels`), so its strength stays `Pixels / 12`. A site with no lit pixel is skipped.
The steady light (`LAMP_ANIM_LIGHT`, at the loop's mean place) and the chase share are unchanged.

The sites are used only when every lamp that a frame's own scan finds lies within 9 px of a site lit in that
frame (`Fixed`). Lights that move over the art fail this test and keep their per-frame flares, as before.
Offline replica over the temperate building animations:

| Fixed sites | Per frame (the light moves in the art) |
|---|---|
| GACNST_C (3 sites, the steady frame's), GACTWR_A, GASPOT_A, NAHAND_A, NAREFN_B, NAREFN_C, GAWEAP_B, GAFIRE_B, GASILO_A/B, NAMISL_B, NAPOST_A and others | GAPOWR_A and NAPOWR_A (mast lights climbing), GACNST_D (welding sparks), GAWEAP_A (sweep), GAHPAD_A, NAHPAD_A, NARADR_A, NATECH_A, NAAPWR_A, NAWAST_B, CAARAY_A |

On the yard the seven dots (four body flares and three overlay sites) now keep their places for the whole loop,
and the chase is a brightness ripple: while its lamp is dimmed, a site drops from 10 lit pixels to 5 or 1. The
Component Tower's status dot stays on one pixel. The `[GPULIGHT_ANIMLAMP]` log line now ends with
`flares=fixed|per-frame sites=<n>`.

### 23.2 Bibs and door pads are ground

**Cause.** Since R13 every structure-material pixel in a building's box is body. A bib (`BibShape`, for example
the Nod refinery's NTREFNBB) and the `UnderDoorAnim` pad are drawn flat on the ground with `ZGRAD_GROUND`. So
lamp lights were cut off them, the building's key light and its even fill lit them, and the tower beam put
them on the footprint box's wall. The bib read as a pale plate with a hard outline under the building.

**Fix.** In the light pass, a structure pixel whose decoded height is within `BLD_FLAT_LO` (20 leptons) of its
building's base is flat (`bflat`). From `BLD_FLAT_HI` (40) it is body, with a smooth change between. A flat pad
decodes about 9 leptons above the base: its depth is one row nearer than the ground (`zadjust - 1`, about 8.7
leptons a row). The base height is part of the zadjust, so this also holds on raised ground. A body drawn with
the shared z-shape has no pixel in the band (offline replica on NTREFN, GTCNST, GTPOWR, NTHAND, GTWEAP, GTSPOT,
GTLITE: the z-shape keys every body pixel about 17 rows or more nearer than the image's bottom row). The band
also takes the other structure sprites drawn with the ground gradient (Firestorm wall sections, the two flat
laser fence frames, open gate frames) and the bottom two or three rows of upright art drawn without a z-shape.
A flat pixel:
- is not body (`bbody` times `1 - bflat`): lamp lights and panel pools spill over it, and the key light leaves it;
- takes the tower's ground cone (`ground_pix`), so the spot crosses a bib as it crosses the ground and never
  goes through the footprint box test;
- takes the ground's lamp headroom (`lamp_world`).

Without material maps nothing changes (the elevation test applies as before).

### 23.3 Tower beam on walls from the real lamp

**Cause.** The beam's body path projected box points from the steepened apex `ConeZ` (`TOWER_CONE_STEEP` 2,
i19 R1). On a footprint box that made the beam a vertical cylinder standing on the pool. A wall it reached
took a straight-sided slab from its foot to near the lamp's height, at up to 1.44 times the pool's peak
(`TOWER_NEAR_MAX` 1.6).

**Fix.** A pixel placed on a footprint box takes k from the real lamp (`apex_b = body_box ? lamp z : apex`). The
lit patch on a wall facing the tower is curved. It joins the ground pool at the wall's foot and rises higher the
nearer the wall stands to the tower. `TOWER_NEAR_MAX` goes from 1.6 to 1.0, so no wall is brighter than the pool
(the offline replica's peak drops from 1.44 to 0.90). Off-box points (rubble, Tiberium, the foot of trees) keep
the steep apex. The ground pool is unchanged.

### 23.4 Light posts light from their panels

**Before.** A light post's rules light (`LightIntensity`) was one POINT light at ground level with a reach of up
to 1400 leptons, added as a screen blend: a flat coloured mass round the foot. This applies to GALITE and to
every type drawn with its art (REDLAMP, GRENLAMP and the other coloured posts).

**Now (GPU light pass, art `GALITE`).** The post's head has a pale lamp panel on each side (frame 0 of
GTLITE/GALITE, centres (-5,-7) and (4,-7) from the shape centre, 19 rows above the foot). As their stripes run,
the left panel faces +Y and the right one +X. Each panel:
- shows a flare (a body lamp: halo, core, streak and bloom) in the post's light colour. The flare also gives the
  post and the buildings within two cells their key light (21.11). The body scan merges the two panels into
  one lamp between them, so with panel flares on, a scanned lamp within 9 px of a panel is skipped. The panel
  flares are thrown on body frame 0 only; the damaged frame keeps its scanned lamps;
- throws one pool: a POINT light with the new flag `GPU_LIGHT_PANEL` at the panel. It stands `PANEL_OUT` (40
  leptons) out from the centre and `PANEL_ROWS` (19 rows, divided by pixels per lepton) up, with reach
  `PANEL_REACH` (1000) in true 3D distance (`KZ` 1) and a shadow traced from the panel. The panel's facing
  (`DirX`, `DirY`) shapes its weight as `mix(PANEL_BACK, 1, ((1 + cos) / 2)^2)`, with `PANEL_BACK` 0.25, and the
  weight is full all round within 96 leptons of the panel. With both panels, the pool is about three times
  as strong in front of the post (toward +X +Y, down the screen) as behind it;
- blends as the tower pools do (`Pool_Add`: 75 % is a multiple of the pixel's own colour, growing on dark
  ground), so the ground keeps its texture and darks and the light tints them;
- does not light building bodies, which take their key light instead. It lights the ground and flat pixels.

Each panel's strength is `PANEL_SHARE` (0.6) of the old rules light. The per-object light on units and the
vehicles lit per pixel take the panel pools as point lights, both with the facing lobe.

**Uniform.** `u_wlLook`: x `BLD_FLAT_LO`, y `BLD_FLAT_HI`, z `PANEL_BACK`.

**Limits.** The panel places were read by hand from the art (GALITE frame 0), not scanned at run time, so a
replaced post art needs new values. Only the two panels the art shows throw light. The tower beam on walls is
checked only by the offline replica of the shader formula. Nothing was run in game.

### 23.5 Aprons painted into body art (n22-cy-pad, 2026-11-20; not built by the lane, not run)

User report on 0.2.22: "See the light edge on the construction yard? This seems to be a bug." Diagnosis:
`_triage/m22-cy-edge.md`.

**Cause.** The Construction Yard (`GACNST`, used by both sides) has no `BibShape`. Its concrete pad is part of the
body frames of GTCNST/GACNST, so the pad's depth comes from the shared z-shape: every pad pixel decodes 340 leptons
or more above the base and never reaches the flat band of 23.2. The light pass lit it as body, with the yard's key
light and its even fill (`LAMP_FILL`). At night the pad stood out from the ground beside it as a pale plate with
the art's outline.

**Fix.** The GPU sprite pass draws the pad's pixels at the depth a bib would have there. The light pass then treats
them as flat through 23.2, unchanged: no key fill, lamp pools and tower discs land on the pad, ground lamp headroom.
- `building.cpp` keeps a per-image table, `BuildingApronRows`. A row gives canvas rows `Row0 .. Row1`, an x bound
  `X0 + Slope * (row - Row0)` (a pixel left of it is apron), and `BuildupFrom`. `BuildingClass::Draw_It` tags the
  body draw with `GpuSprite_Set_Apron` when the image is the type's own body (frames 0 to half the count) or its
  build-up from `BuildupFrom` on, and the building is not translucent. The tag carries the bib's z adjust less the
  body's (`-1 - zadjust`).
- `GpuSprite_Record_Shape` copies the tag into a z-shaped, non-shadow, non-interface record as image-local rows,
  bound and the depth key at image row 0: the body's key (fixed at its bottom row) plus the image height less 1
  plus that difference. A bib's key falls by one per row from there. The record's twelfth parameter texel
  (`DATA_TEXELS` 12) holds x bound, `1 + row0 + 4096 row1`, key and slope; zero when untagged.
- `fs_gpusprite.sc`: a pixel is apron when the record is an 8-bit z-shaped image (not TC32, not a voxel), has no
  sprite effect, is drawn opaque, lies in the rows and left of the bound, and its palette index is outside the
  house colour (16 .. 31: the crane arm and the arch stay body). `Sprite_Depth` takes the apron key; the colour
  pass and the structure material pass both pass it, so the material pass's EQUAL test still matches.

The pad's brightness is unchanged: the body and a bib are both drawn at the cell's brightness plus `ExtraLight`
(`BuildingClass::Apparent_Brightness` has no night floor; only `TechnoClass`'s has one).

**The table.**

| Image | Rows | X0, slope | Body frames | Build-up frames | Pixels per frame |
|---|---|---|---|---|---|
| GACNST | 99 .. 136 | 44, 0.5 | 0 .. 2 | 20 .. 23 of 24 | 856 to 897 on body frames, 860 on build-up 20 .. 23 |

The rule was measured on the art (`_triage/m22-work/cy-edge/apron_mask.py` for the body frames). On build-up
frames 20 to 23 of GTCNSTMK and GACNSTMK it selects exactly the 860 pixels of body frame 0's pad, with the same
palette indices, so the pad does not change when construction ends. Before frame 20 the unfolding yard covers parts
of the region (4 to 102 pixels the finished pad does not have), so those frames are left as body.

**Other stock structures.** Frame 0 of every structure SHP in both theatres was looked at, then the bottom rows of
the candidates measured. No other one gets a row:
- The helipads (GAHPAD, NAHPAD), refinery, war factories and the service depot hold their pad in `BibShape`
  (GTHPADBB is the whole 72 x 38 pad), which 23.2 already treats as ground. Their build-up frames paint the pad as
  body and the bib appears when construction ends; not covered.
- The Firestorm generator, barracks, upgrade centre, SAM site, Civilian Array and gates stand on raised slabs with
  a side face or bevel along the front edge (2 to 4 pixels on the SAM site, the array and the upgrade centre),
  not on a flush pad.
- The civilian armory (CAARMR) has flush ground painted between its bunkers and fence. Its shape is not a region
  of this row kind; not covered.

**Effects.** A unit standing behind the pad's edge is no longer hidden by it, and unit shadows fall on it, as on a
bib. The yard's own animations draw nearer than the pad. Only true-colour frames of the GPU world view use the
apron; parity frames and the classic CPU view are unchanged. Render only, in every ruleset; nothing is saved.

**Limits.** A light from outside never reaches the pad (the shadow trace starts on the yard's own occluder cells),
as for bibs. Since section 26 this no longer holds for the Light Tower's pool, which traces on the tower map. A TC32 twin of the yard would keep the old look (the rule reads palette indices); none is installed.

## 24. Object lamp tint in steps of 50 (n22-tint, 2026-11-20; not built by the lane, not run)

Diagnosis: `_triage/m22-cyan-power.md`. This applies to both views and every look, not only the GPU world view.

**Before.** Vehicles, infantry, aircraft, structures, veins and Riparius flora draw through
`ColorScheme::Converter_For_Tint` with the tint of their cell (`techno.cpp` `Object_Converter`, `building.cpp`,
`cell.cpp`, `vein.cpp`, `tibflora.cpp`). Each channel was rounded to the nearest 250 of 1000. Under a coloured lamp
one channel could round down while another rounded up, so an object near a rounding edge was drawn up to a third
off in one channel against its neighbour and the ground. On GDI mission 1 at night two of three Power Plants were
drawn 500/750/1000 and the third 750/750/1000.

**Now.** Each channel is clamped to 0 .. 2000 and rounded to the nearest 50 (`code/objecttint.h`
`Object_Tint_Quantize`, `OBJECT_TINT_STEP`). The two plants are drawn 600/650/1000 and the third 700/750/1000. An
object is at most 25 per channel off its cell tint. The ground keeps its own rounding (16, `lightcalc.cpp`
`Clamp_Tile_RGB`). The tint cache holds 64 converters per colour scheme instead of 32 (`scheme.cpp`
`OBJECT_TINT_CACHE`). Render only: converters are not saved, not in the sync check and not read by the simulation.
No option; the old steps were a fault.

**Unchanged.** A tint that rounds to 1000/1000/1000 still draws through the scheme's own converter, so objects
under neutral light (no lamp, an uncoloured scene) draw exactly as before in the Classic look and the classic view.
That holds now for channels 975 .. 1024 instead of 875 .. 1124. Schemes built with one intensity level, buildings
drawn with the terrain palette (they use the cell's tile drawer) and the ground are not affected. Under a coloured
lamp or a tinted scene the Classic look changes like the Modern HD look: it follows the cell tint more closely.
Whether the Classic look should draw objects through the plain scheme converter, as upstream OpenTS does, is still
open (`m22-cyan-power.md` section 7).

**Memory [C from the source, E for heap overhead].** One converter on the 16-bit draw surface holds a 256 x 63
level table of 2 bytes (32,256 bytes), the true-colour scales and ramps (about 1.8 KB), 91 blitter objects
(about 2 KB) and the object (about 0.5 KB): about 37 KB. A scheme gets a cache only when an object of that colour is
drawn off the neutral tint. A cache is emptied only when the scheme's converters are rebuilt at scenario start.

| Case | Converters | Memory |
|---|---|---|
| One scheme, full cache | 64 (was 32) | 2.4 MB (was 1.2 MB) |
| Distinct tints on GDI1A at night, whole map | 52 (was 12) | fits one cache, nothing evicted |
| Large battle: 8 houses (one also draws the veins), 2 neutral houses, 11 civilian car colours, the Riparius scheme, every cache full | 22 x 64 = 1,408 (was 704) | about 52 MB (was 26 MB) |
| Every 63-level scheme in rules (61) full, not reachable in play | 3,904 | about 144 MB |

A cache fills over a long game when the day-night clock moves the scene tint, since old tints stay until evicted.
The executable is large-address aware.

**When a cache is full.** The least recently used converter of that scheme is replaced. Its delete waits until the
GPU frame that may still hold it is emitted (`GpuSprite_Defer_Delete`). A converter asked for within the last second
(`OBJECT_TINT_HOLD_MS` = 1000, wall clock, render only) is never replaced: when every slot is that fresh, the object
is drawn with the closest tint the cache holds (smallest sum of channel differences) and nothing is built. So a view
that needs more than 64 tints of one scheme does not rebuild converters every frame; the tints past 64 are
approximated. The build time of one converter is not measured. The GPU colour table
slots (252 a frame, keyed by converter and remap) borrow the nearest tint's slot when all are in use, and that tint
is now at most one step of 50 away. TC32 sidecar art drawn in true colour has 64 lighting slots a frame; when they are
all in use a sprite falls back to its 8-bit frame. Both counts show in the `[GPUSPRITE_LOSS]` log line.

**Test.** `tests/objecttint` (`ObjectTintTest`): the plant tints above, every value 0 .. 2000 rounds by at most 25,
never decreases as the input rises and is stable when rounded again, the clamps, and 1000 kept.

**Limits.** Not run in game. If an object crossing a lamp's edge hitches, use a step of 100 (`OBJECT_TINT_STEP`) or
build converters ahead of need.

## 25. Civilian paint drawn unlit (r22-civ-light, 2026-11-20; not built by the lane, not run)

User: "Some civilian vehicles still look brighter than the environment" and "Possible civilian infantry/sprites weren't
light mapped either." Per-type trace: `_triage/done/r22-civ-light.md`.

**Cause.** `RulesClass::Color_Schemes` (rules.cpp) builds two schemes for every `[Colors]` entry: a flat one with
one intensity level, then a lit one with 63. `ColorSchemes` index 2k is colour k flat and 2k+1 is colour k lit. The
civilian paint list in `TechnoClass::Object_Converter` (techno.cpp) held `[Colors]` positions and used them as
`ColorSchemes` indices. Six of its eleven entries were even, so they picked flat schemes: 18 Red, 12 Black,
22 Burgandy, 46 DarkBlue, 4 DarkGold, 32 Magenta. The other five gave lit schemes of the wrong colour (9 Grey,
29 DarkOrange, 1 LightGold, 35 DarkMagenta, 43 LightBlue). `ColorScheme::Converter_For_Tint` returns the flat
converter as it is when it has one level. Its single translator row is the art colour at level 1000, and it carries
no cell tint. The CPU blitters, the GPU colour table (`Fill_Slot`: every row is that one row) and the true-colour table
therefore draw the object at full daylight whatever its brightness. The pick is `(ID x 4) mod 11`, so 6 of every 11
unarmed civilian vehicles (cars, buses, the camper, the pickup, trucks, trains and wagons, the baby visceroid) and
every infantryman of a passive house (civilians, the technician, any infantry a map gives to Neutral or Special) were
unlit and untinted.

**Arithmetic.** At midnight on the hour table the ground at level 0 draws at about 400 (0.40 of its art colour). A
military vehicle on the same cell draws at 400 + `ExtraUnitLight` 200 = 600, plus at most the 0.55 night floor. A
flat-scheme car draws at 1.0. That is 1.67 times the military vehicle and 2.5 times the ground, and it misses the
moonlit 82/92/118 % tint. In R8's screenshot (`civilian_vehicles_unlit.png`) the car is entry 32, flat Magenta: its
paint averages (218, 110, 186). The top of the Magenta ramp is about (250, 130, 206), so the car is at about 0.88 of
full daylight on a road at (14, 16, 19).

**Fix.** `Object_Converter` keeps the eleven colour names (Red, Cyan, Gold, LightPurple, Green, LightOrange, Blue,
LightLime, Grey, Teal, Peach) and resolves them with `Fetch_Scheme_Index_By_Name(name, NUM_INTENSITY_LEVELS)`. It
looks them up again whenever the scheme list changes. A name that is not found keeps the house scheme. Every
civilian paint is now a lit scheme and takes the cell's brightness, tint, night lamp lift and light pass the way a
military unit's house colour does. The colours shown are now the ones R8 chose. Before this fix the shown list was
Grey, DarkOrange, LightGold, Red, DarkMagenta, Black, Burgandy, DarkBlue, DarkGold, Magenta and LightBlue.
Drawing only: the pick is still the synced ID, and nothing is saved.

**Night floor (review).** R8's exemption of unarmed passive units from the night floor in
`TechnoClass::Apparent_Brightness` is removed. It answered the flat paint, not the floor. With lit paint a civilian
car takes the same floor as an APC, harvester or MCV, so it is never darker than them in a dark cell (under a bridge,
an overshadowed cell, a dark slope). On open ground at midnight the floor does not bind: the car draws at 400 + 200 =
600 against a floor of 0.55 x the reference ambient (467 to 550 for ambients 0.85 to 1.0), the same as the APC beside
it.

**Left as it is.** The floor is applied unevenly among military vehicles. A turreted voxel vehicle is blitted from its
compose surface with the raw brightness (`UnitClass::Unit_Draw_Voxel`,
`Unit_Blit_Voxel(*old_surface, xdrawpoint, rect, brightness)`), so it gets no floor. A vehicle without a turret goes
through `TechnoClass::Draw_Voxel`, which applies `Apparent_Brightness`. Civilian cars have no turret and follow the
APC.

## 26. Light Tower light on whole buildings (v22, 2026-11-20; built, not run)

User report on 0.2.28: "Currently the light maps on portions of building assemblies (sometimes buildings are separated
into assets two for some purpose, like the GDI factory and it's almost like one blocks the other. Buildings that are
further southeast of it would not lit. The tower itself even has some clipping." Diagnoses: `_triage/v22-diag-A.md`,
`_triage/v22-diag-B.md`; lane note `_triage/done/v22-light-tower.md`. GPU light pass only; the classic CPU view and
the CPU drawer are unchanged. Render only, every ruleset, nothing saved.

### 26.1 Causes

- **The light pass guessed which building a pixel belongs to.** Every structure body is drawn with the shared z-shape
  BUILDNGZ (bytes less 39, `BuildingTypeClass::Fetch_Z_Data`). Its depth key is a template, not the art's surface, so
  the plain decode stands up to 4/3 too high and toward the viewer. The record picked from it (16.4) was the pixel's
  own building for 42 % of the Light Tower's pixels, 88 % of a War Factory's and 13 to 57 % of a power plant's in the
  screenshot layout (offline replica). The rest took the building in front or none. The tower's upper part took the
  War Factory's record, so the factory's key light (21.11) lay on it and the tower's own key light stopped at a line
  about 30 rows up.
- **A building shaded itself.** The occluder map raises every foundation cell to 200 x `Height=`, pad cells included,
  and the tower traces started on those cells: pads and the ground inside a footprint never took the pool.
- **Faces down the screen from a tower face away from its lamp, and roofs stood level with it.** The beam lit a box
  face only by its facing to the real lamp (430 up), and the footprint box stood at 200 x `Height=` (a War Factory 400,
  its art about 210). A building south or east of a tower took nothing wherever the spot swept.
- **The pool's shadows came from the real lamp while the pool is projected from the steepened apex (i19 R1).** A
  building as tall as the lamp threw its shadow over the whole pool behind it.
- **Units on a pad.** The per-object light's block test (`Gpu_Light_Blocked`) counted the pad's own building
  between a pool on the pad and a unit on it.

### 26.2 What the light pass does now

- **The building that drew a pixel is known.** `BuildingClass::Draw_It` asks the sprite pass for the body record's
  key (`GpuSprite_Begin_Body_Key` / `GpuSprite_End_Body_Key`: the record's `Z0` and the view pixel of the z-shape's
  first byte) and hands it to the light pass with the z-shape's bytes (`GpuLight_Set_Building_Body`). The building
  record grows from four to six texels: texel 4 holds the key, the z-shape origin and the body box's height, texel 5
  the body box. The z-shape is an R8 texture on sampler 7 (`s_wlZShape`, `u_wlZShape`). A pixel (structure material,
  or no material data) whose depth key equals a record's key less the z-shape byte at the pixel (the sprite pass's own
  lookup), inside that record's screen box, belongs to that building. Animations lying on the body keep the body's
  key, so they count as the body. A key that reads as flat ground on the record's base (the 23.2 flat test) is never
  claimed: bibs, door pads, the yard's apron and bare ground meet a body's keys by chance on lines one or two pixels
  thick, and keep the plain decode and the flat test. The foot of a body that decodes flat (about 1 to 2 % of a power
  plant's pixels) keeps them too, as in 0.2.28. When two records match, the one whose body box the pixel's view ray
  meets wins (two identical buildings side by side write equal keys along a line between them). A TC32 body (drawn
  with the plain gradient), buildings 6 or more cells wide (no z-shape) and light posts (GALITE art; their record
  carries no owner) keep the old selection. Corrected by ll22 (26.7): until then the keys never reached the records
  in the game, so no pixel was owned; bodies without a key now own their pixels by their body box, light posts still
  not.
- **Which lights use it.** The key light, the side and height factors of POINT and POOL lights (16.4; headlights
  among them) and the tower beam use the owner. A lamp light leaves out a body pixel by the owner's body share or the
  plain decode's, whichever is more, so a body its key light covers takes no lamp light anywhere on it (before, the
  upper part, where the plain decode found no record, took the lamp light instead of the key light). Lamp lights keep
  the plain decode's record for their side and height factors, and the light posts' panel pools keep it for both, so
  light posts light as before.
- **The body box** (`tactical.cpp` `Gpu_Light_Body_Box`, cached per type and art) comes from frame 0 of the type's
  art. Foundation cells whose centre shows the bib and not the body are flat pads (GTWEAP, NTWEAP, NTREFN: X 2 and 3 of
  4 x 3). The box is the other cells' bounding rectangle. Its height is the least height whose outline holds every body
  pixel in the box's columns: GTWEAP 210 (`Height=` gives 400), GTPOWR 266 (400), GTSPOT 448 (600), GTRADR 280 (600),
  NTRADR 115 (600), NTREFN 405 (400), GTCNST 210 (200), GTPILE 176 (200). At least 50, at most 2000.
- **The tower map.** The occluder texture is RG16. R is the map as before (other lights, the ambient darkening and the
  water effects read only R). G is the tower beams' copy (`GpuLight_Tower_Occluders`): structures stand on their body
  cells only, at base + the body box's height; pads are ground. Every trace of a tower disc reads G.
- **An owned pixel** lies where its view ray enters its building's body box. A pixel beyond the box (art over a pad)
  takes the whole foundation box, else the ray's point on the building's base.
  - Its own tower (the lamp stands over its foundation) keeps the b19 rule, measured at that point: the tower never
    takes its own beam.
  - On the roof it takes the pool as the ground does: the cone from the steepened apex, `Tower_Face` toward the apex
    (a roof under a pool a thousand leptons out takes about 0.87 of the ground's light), traced to the apex. Changed
    by ee22 (26.6): the roof stands at a height per column, and takes the ground's factor.
  - On a face it takes the beam from the real lamp as in 0.2.20 (the approved wall light: facing and inverse square),
    traced to the lamp, or the bounce of the lit ground in front of it, whichever is more. The bounce is
    `TOWER_SPILL` (0.40) x the pool's weight on the ground `TOWER_SPILL_OUT` (96) leptons in front of the face's foot,
    traced to the apex, times 1 at the foot down to `TOWER_SPILL_TOP` (0.50) at the box top, times the baked AO
    share. A face turned away from the lamp, which is every visible face of a building down the screen from the
    tower, is lit this way when the pool lies at its foot.
- **The ground, bibs and pads** take the cone as before; their shadows are traced on the tower map to the apex the
  pool is projected from. Unowned pixels (walls, which are overlays, trees, Tiberium, rubble) keep the b44 path and
  the real lamp, on the tower map. The per-pixel vehicles' disc light is traced as the ground under them.
- **Units on a pad.** For tower discs, `Gpu_Light_Blocked` skips a sample on a pad cell.
- `Light_Rect` reaches 600 leptons up and down from a disc (was its reach, 302), for the faces of tall structures in
  the pool.
- Uniform `u_wlTower2`: x `TOWER_SPILL`, y `TOWER_SPILL_TOP`, z `TOWER_SPILL_OUT`, w the tower map is bound.

### 26.3 Offline result

Replica of the shader on the v22-diag-A scene (screenshot-2 layout: Light Tower, War Factory right-down of it, power
plants up and down the screen; real art; baked maps not used): `_triage/v22-work/fix/`. Lit pixels (weight over 0.05)
before and after: War Factory body 0 to 1,914 and its pad 0 to 1,417 with the spot on the pad; the power plant down
the screen 0 to 666 with the spot on it; the ground beside the factory 0 to 390 and 0 to 869 at +15 and +30 degrees;
open ground unchanged. The body pixels take their own record: tower 42 to 100 %, factory 88 to 100 %, plants 13 and
57 to 98.4 and 99.6 % (the rest decode flat and keep the flat test). No bib or ground pixel is claimed; without the
flat test 68 of the factory pad's pixels were, and at +15 degrees 27 of them stood dark in the lit pool. Pictures:
`v22-fix_before_after.png`, `v22-fix_ownership.png` (drawn before the review's flat test).

### 26.4 Cost [E, nothing measured]

Per pixel in tiles holding a light and building records: one more record texel and one z-shape read per record until
the owner is found (typically 2 to 6 records, at most 16), three more and one box test on a match. Tower pixels: one bounce trace more on
faces. CPU: one box lookup per building and frame (the art is scanned once per type), the second occluder copy
(512 KB more, uploaded interleaved with the first, changed rectangle only), one record search per building body draw.

### 26.5 Limits

- Box model: art lower or narrower than its body box (domes, drums, towers standing inside the footprint) is lit as
  the box's roof or faces, so a drum's visible side inside the pool takes the pool as a roof does. (Roof heights per
  column since ee22, 26.6.)
- The body box and the pads come from frame 0 of the art; damaged and build-up frames use the same box.
- Animations that hang outside the body (radar dishes, the barracks flag) carry the ground's key and are lit as the
  ground behind the building, as before.
- The Light Tower's cap flares are still hidden by the tower's own depth (the flare test); not changed.
- Ground shadows inside a pool are traced to the apex, about 2,000 up, not to the lamp at 430. A wall (120 high) in a
  pool a thousand leptons from the lamp shades about 64 leptons of ground behind it, where 0.2.20 shaded about 387,
  more than the pool's radius. A wall standing across a pool therefore no longer cuts off the pool's far side. To go
  back, the ground path's trace in `fs_worldlight.sc` DISC goes to `t2.y` instead of `apex`.
- Not run in game; `TOWER_SPILL*` are estimates.

### 26.6 Roofs at their own height (ee22-roof, 2026-11-20; not built by the lane, not run)

User report on 0.2.31: "Did not address the problem of [picture] spot lighting not really touching the top of
buildings. You can also see a staircasing issue on the red structure (construction yard)". Diagnoses:
`_triage/ee22-roof-diag-A.md`, `_triage/ee22-roof-diag-B.md`; lane note `_triage/done/ee22-roof.md`. GPU light pass
only, tower discs only; render only, every ruleset, nothing saved.

Causes (both diagnoses agree; checked in the source):

- The body box had one flat roof as high as the type's tallest art pixel (`Gpu_Light_Body_Box`). Arched, domed,
  sloped and low roofs stand well below it, and spikes (chimneys, antennas, spires) set it: the Construction Yard 211
  over a barrel roof 60 to 170 high, the Nod War Factory 293, the refinery 406. An owned roof pixel was placed where its
  view ray meets that roof, so its point slid toward the viewer by about 1.2 leptons in X and in Y per lepton of error,
  and the pool's cone, tested there, fell mostly beside the building's outline.
- The staircase: the yard's apron (23.5) takes the pool as ground, and the body pixels beside it (crane boom, crane
  base, arch) took 0. The light ended on their art edge, one art pixel at a time (about 2.4 screen pixels at the
  user's zoom).
- A second hard line: the roof rule (cone from the apex) against the face rule (lamp beam or bounce) along the box's
  front top edge.

What the light pass does now:

- **Roof per column.** `Gpu_Light_Body_Box` also keeps `Roof`: per column of frame 0 the height that puts the column's
  top body pixel on the box's back edge (the box height's own fit, taken per column, at most the box height). Plateaus
  narrower than `ROOF_SPIKE_COLS` (9) are removed (a minimum then a maximum over 9 columns), then a triangle blur over
  `ROOF_BLUR_COLS` (25), never below `ROOF_FLOOR` (24). Replica values: the yard's left (arch) columns about 36 to 45,
  its ridge up to 183; median per type 24 to 131.
- `GpuLight_Add_Building` takes the profile and the view ray X - Y of its first column. The building record grows to
  seven texels: texel 6 holds the profile's first data texel, that X - Y and the count. Each type's profile is staged
  once per frame after the records, four heights a texel.
- **Owned pixel placement** (`fs_worldlight.sc` DISC body path): the ray meets the body box with the roof at its
  column's height, linear between columns. A ray that passes over that roof (a chimney, an antenna) lies on the box's
  back edge at its own height and takes the roof rule. A ray beside the box takes the whole foundation at the box
  height, as before. The owner match (which body a key belongs to) still tests the full box.
- **The roof takes the ground's factor**: the cone from the apex as before, with the material factor a structure
  pixel on the ground takes (`Mat_Factor`, 1 without maps) instead of the cosine to the apex.
- **Roof-to-face edge.** Within `ROOF_EDGE_ROWS` (3, `u_wlLook.w`) view rows each side of the roof's front edge both
  rules are taken at the pixel's point and blended (smoothstep); a roof pixel there is taken as on the nearer front
  face. The bounce's height share runs to the column's roof height.
- Unchanged: the face rule (beam from the real lamp, bounce), the ground path, unowned pixels (walls, trees, units),
  the ownership by key, the tower occluder map (box height), light posts (no owner, so no profile), every other light.
- 0.2.32 and 0.2.33 showed none of this: no pixel was owned in the game (26.7).

Offline result (`_triage/ee22-work/roof-fix/`, the roof-B replica with this change; real art and baked maps):

- The picture's layout (pool 140, 460 from the yard's corner, tower 1,000 toward -X): yard body pixels lit above 0.3
  from 76 to 960. The arch, the left roof, the boom and the apron light as one pool (`yard_picture_layout_B.png`,
  `yard_picture_layout_crop8x.png`). diag-A's fit (pool 150, 450, tower cell -4, 0): 115 to 1,037.
- Largest step between neighbouring yard pixels in that scene: 1.42 to 0.37 (apron against crane base, on the pool's
  rim). A pool beside the yard still lights none of it; a pool on its middle lights the ridge.
- Seven structures, pool centred and at the back-left, tower toward -X and +Y (`sweep_before_after.png`,
  `sweep_counts.txt`): body pixels lit above 0.3 rise in every case, e.g. Nod War Factory 127 to 1,578, refinery 179 to
  1,414, Hand of Nod 0 to 973 (pool at the back-left).

Limits:

- The profile is a lower bound for arches and bunkers (the top pixel stands on the back edge), so the pool on such a
  roof sits a little lower on screen than true, continuous with the ground around.
- Tall narrow parts (cooling towers, stacks) take a V of light: the blur lowers their edges, and their middle columns
  keep a high roof whose front face turns from the light. Spikes lie on the box's back edge, so a chimney in the middle
  of a roof is lit as if at the back.
- Low parts in front of a high column (the yard's crane base) are placed at the column's roof: a step of up to about
  0.4 stays where the pool's rim crosses them beside the apron.
- A face turned away from the tower still meets a lit bib or pad at its foot with a step (the 26.2 face rule).
- Frame 0 only; profiles are in 1x view pixels (the light pass works in tactical pixels at every zoom).
- Cost [E]: one record texel and two profile texel reads per owned body pixel in a tower disc, both rules on the six
  rows round a roof edge. CPU: the per-column fit once per type. Not measured.

### 26.7 Body keys reach the light pass; every building record can own its pixels (ll22-roof, 2026-11-21; not built by the lane, not run)

User report on 0.2.33: "The lighting fix is applicable to every structure in the game, buildable and otherwise. I'm
also unclear if it was applied as the game renders it the same way as it did previously". Lane note
`_triage/done/ll22-roof.md`; independent diagnosis `_triage/ll22-roof-ag-diag.md` (same cause). GPU light pass only;
render only, every ruleset, nothing saved.

Cause: the owned path of 26.2 and 26.6 never ran in the game, from 0.2.29 (1af1b948) to 0.2.33.

- Every frame of the GPU world view is a full tactical redraw (`gscreen.cpp` `GScreenClass::Render`, passes PAN,
  BACKGROUND, FOREGROUND at 598 to 605). Building bodies are drawn only in the BACKGROUND pass (`Render_Buildings`,
  `tactical.cpp:4044` in 0.2.33); the FOREGROUND `Draw_Objects` renders buildings with `extras_only` (`:8293`).
- So `BuildingClass::Draw_It` handed its body key in (`building.cpp:1325-1332`) before the FOREGROUND pass made this
  frame's records (`GpuLight_Begin_Frame`, `tactical.cpp:4151`; `GpuLight_Add_Building`, `:1605`). The record list was
  empty then (the last `GpuLight_End_Frame` cleared it, `gpulight.cpp:1212`), so `GpuLight_Set_Building_Body`
  (`:793`) matched nothing and never set the z-shape bytes; `GpuLight_Begin_Frame` also cleared them (`:726`).
- Every record was staged with key 0 and the z-shape texture was never made, so `u_wlZShape.z` was 0
  (`gpulight.cpp:1421`) and no pixel was owned (`fs_worldlight.sc:786`, `:803`). Every building pixel took the unowned
  path: the footprint box at 200 x `Height=` and the face rule. Roofs stayed as dark as before 0.2.29. The offline
  replicas built the records first, so they could not show it.

What changed:

- `GpuLight_Set_Building_Body` keeps the key in a pending list (at most 4,096; cleared when full). `GpuLight_End_Frame`
  first gives each record the last key handed in for its owner and the z-shape bytes, then forgets the list;
  `GpuLight_Clear` forgets it too. Keys whose owner has no record that frame (off the view, fogged, cloaked) are dropped.
- **Records without a key own their pixels by the body box.** A record with an owner whose body handed in no key (b4.x
  0) owns a structure or no-material pixel inside its screen box, not flat on its base (the 23.2 flat test), whose view
  ray meets its body box, when no key matches. A key match always wins over such a claim. This covers bodies drawn
  without the z-shape: the UFO (6 x 4, `building.cpp:1306` gives wide foundations no z-shape), CITY14 (frame 0 not
  RLE-compressed; `GpuSprite_Record_Shape` gives only RLE frames the z-shape) and gates while open or moving (the
  gate branch of `Draw_It` draws without it). Light post records (no owner) carry b4.x = -1 and are never claimed, so
  light posts light as d22 left them.
- `[GPULIGHT_ROOF]` log line, with `[GPULIGHT_LAMPS]` (every 256th light frame), from the last staged frame:
  `records` (building records gathered), `owners`, `bodies` (keys handed in), `keyed` (records that took one),
  `unmatched`, `box_only` (owned records without a key), `profiles` and `roof_columns` (roof profiles staged and their
  heights), `staged` (the building block went to the GPU), `zshape` (the z-shape texture was bound at the last submit),
  `pools` (tower discs, two per lit tower), `pool_records` (owned records whose body box a disc reaches on the
  ground). In 0.2.33 the line would have read `keyed=0 zshape=0` on every frame. No per-pixel count: the D3D12
  backend's occlusion queries are binary and surface only when bgfx's 256-entry ring wraps
  (`thirdparty/.../renderer_d3d12.cpp` 7235 to 7266), and a render-target read back is more than a log line needs.

What this turns on for the first time in the game (all of it designed in 26.2 and 26.6, none of it seen before):

- Roofs take the pool at their column's height, as the ground does (26.6), on every building with a record.
- Faces take the lamp beam or the bounce of the lit ground in front of them (26.2).
- The building key light (21.11) covers the whole owned body, and lamp lights stay off it; the side and height factors
  of structure lights and headlights use the owning building.

Which structures are covered, and which not:

- Covered: every `BuildingClass` structure with a record, of any house: buildable (GDI, Nod), civilian (`CA*`, `CITY*`,
  `ABAN*`, `BBOARD*`), tech and neutral; gates (by key when shut, by box while opening, open or closing; the open
  frames are drawn flat and light as ground); laser fence posts.
- Walls (`GAWALL`, `NAWALL`, `GASAND` and the civilian fences) become overlays when placed: no building, no record, no
  body box. They keep the upright path: lit from their own point by the beam, their tops by their baked normals.
  `Gpu_Light_Update_Occluders` also leaves out any building that is still a wall (`tactical.cpp:1589`).
- Laser fence sections while lit and Firestorm wall sections are drawn flat (ZGRAD_GROUND, `building.cpp:1315`): they
  read as ground and take the pool as ground. That is unchanged.
- Light posts (GALITE): no owner by design (d22, `tactical.cpp:1602`); a post has no roof to light.
- Voxel turrets on buildings are lit per pixel as vehicles (18), not as the building.
- A building over `BLD_MAX` (512 a frame) or past `BLD_MAX_PER_TILE` (16 in one 64 x 64 tile) has no record there.
- Build-up and deploy frames use the roof of frame 0 for a few seconds.
- Bridges are overlays and terrain, not structures.

Limits of the box claim: it trusts the screen box and the ray, not a key. A no-material sprite (a tree without maps,
an overlay) standing in front of a UFO, CITY14 or a moving gate, inside its screen box, whose ray goes on into the
body box, is lit as part of that body.

Cost [E]: CPU, one hash lookup per body draw and per record a frame, and the pool-to-record test for the log counts
(discs x owned records). GPU: per pixel in tiles with building records, as 26.4 (the key test now also runs on
records without a key, without a z-shape read). Not measured.


## 27. Cliff and bridge shadows cast from the ground heights, painted shadows with a soft edge (sunshadow-1236, reworked by shadow-1273 and shadow-1282, bridges and soft edges for every caster in wave 1300B; built, run in the bench)

The owner (1236): "Terrain/cliff shadows (and possibly building shadows) should be subject to the same cycle infantry and units are". The owner (1273): "Figure out cliffs shadow casting on terrain matching the new unit shadows. Currently it seems like a fixed sprite facing one direction only. Do the same for buildings shadows." The owner (1282): "Cliff shadows need more work than this because of the perspective issues of this isometric layout." The owner (1300B): "Cliff shadows: this likely needs to extend to bridges. I noticed they're all softly rendered, would that be fine for voxels and sprites?" and "Shadows: yeah queue that". Progress files: `_triage/progress-sunshadow-1236.md`, `_triage/progress-shadow-1273.md`, `_triage/progress-shadow-1282.md`. Pictures: `_triage/shots-fixes-1270/shadow-1273/`, `_triage/shots-fixes-1280/shadow-1282/`.

### 27.1 What the cycle is, and what a cliff shadow was

Unit, infantry, building, tree and overlay shadows are the painted shadow frames (section 20.3). The hour and the weather change their darkness (`DaylightLookType::ShadowDark`) and their length (`ShadowStretch`, 1 to 1.3, along the fixed painted direction (41, -12) px). The direction never turns and the engine has no sun azimuth or elevation; the swinging shadows of `shadows.md` were reverted. The only shadows that turn are the ones units cast from lamps (16.2).

The cliff shadow was a sprite as well, and stock: one frame of the shape file `CellShadowShapes` per cliff tile (`IsometricTileTypeClass::Draw_Shadow_Caster`, `isotype.cpp`, table `ShadowCasterCliffInfo`), drawn as a darkening record. It is not in the tile art. Since 26.12.0 the ground casts it instead (27.3) and the shapes are not drawn while it does.

### 27.2 One sun state

`tactical.cpp`, where `GpuSprite_Set_Painted_Shadow` is set each frame, builds `SunShadow::State` (`sunshadow.h`) from the same two numbers (darkness and stretch, both scaled by `Dev_Look(DEVLOOK_DAYLIGHT)`), so the painted shadows and the cliffs' cannot disagree. The direction is the painted direction in map axes: shadows fall to map (+0.25, -0.97), the sun lies to (-0.25, +0.97): low on the viewer's left. It is a pure function of the game frame through `Render_Daylight_Look`; no wall clock.

On when: `Options.SunShading` (the "Sun shading" row, `[Video] SunShading`), a GPU light-pass frame, true-colour terrain and the occluder map filled. On every map, with or without the day clock (without it the hour table holds noon). Off: the stock cliff shadow shapes and the hard-edged structure shadows are drawn, as before. The same state arms the structure shadows of 27.5 (`GpuSprite_Set_Cast_Shadows`), so cliffs and structures switch together.

### 27.3 Terrain

**The geometry of the tile art.** A cliff is a wall on a cell border. CLIFF05 has two cells at height 4 and two at height 0; the rock face is the extra image of the low cell, and its depth bytes put every face pixel on the border between the two cells. A piece that looks straight at the viewer (CLIFF12) has its wall on both upper borders of its cell, so a cliff line that runs across the screen is a staircase of walls in plan. The sun lies to map (-0.25, +0.97), so of the faces the viewer sees, the ones turned to the lower left (outward direction +Y) face the sun and the ones turned to the lower right (+X) have the sun 15 degrees behind them. Shadows fall up and to the right: behind a plateau, where the plateau itself hides the first two cells of them, and as a band at the foot of every face turned to the lower right.

**What was wrong in 26.12.0.** The march read one height per cell with bilinear filtering, so a wall was a ramp one cell wide and the receiver took its cell centre's height with 96 leptons of slack. A face the sun grazes from behind threw nothing; the shadow behind a plateau did not begin at a foot line; where a cliff line ran diagonally the cells showed. Only ground diamonds took the shadow: the painted face never did, and neither did water.

**The fine field** (`sunshadow.h` `Fine_Value`, `Build_Fine`): four values per cell and axis. Each is the bilinear value of the four nearest cell heights; where those four span two levels or more (`CLIFF_STEP` 200 leptons) it is sharpened to a quarter cell across the mid contour (low + range x clamp(4 x share - 1.5)). A straight wall is a step an eighth of a cell to either side of its cell border. A diagonal cliff line is one line through the middle of its staircase (within 0.11 cells). A ramp of one level a cell is left a slope. `gputerrain.cpp` keeps it in `SunShadow::Ground` (below) and as the R channel of an RG16 texture on the terrain shader's sampler 12 (`s_sunOcc`; the light pass's occluder texture is no longer bound there, all 16 samplers of that shader are in use). The map is square, as wide as the square of cells that holds the map (`Map.MapRect`), rounded up to 128 cells (arivruns, 134 x 128: 262 cells, so 384; 1536 x 1536 texels, 9.4 MB on the GPU), so it has its size from the first frame and does not grow as the shroud lifts.

**Keeping the maps current** (`sunshadow.h` `Ground`: `Note`, `Work`; fix round of 2026-12-04). The heights are zero under shroud, so every cell the shroud lifts from changes, and the light pass's refresh finds the changes 8 rows a frame as one box across the map. The first build rebuilt the fine field, the highest-ground map and the reach over that whole box widened by 7 columns and 32 rows, 28 samples a cell with two `lround` calls each: 1 ms when one group of units uncovered ground, up to 4 ms a frame for 30 frames after a reveal of the whole map, 52 ms on the first frame of a game. Now:
- `Ground` holds its own copy of the cell heights (which is also what the object test reads; the 16 copies of the cell height beside the fine texels are gone) and compares the reported box against it: the work follows the cells that differ, not the box.
- Fine field: the 3 x 3 cells round each changed cell, a cell's sixteen texels from its nine heights read once (`Fine_Cell`); level ground is the cell's value in every texel.
- Highest ground of the 5 x 5: a height that rose is written into the 25 cells it lies above; one that fell is looked up again only where it was the highest.
- Reach: the sample offsets and their fall are a table (`Taps`), a cell's samples end where even the map's highest ground could add nothing (`Reach_Cell`), and only cells one of whose samples meets a changed cell of the highest-ground map are touched, out to where that cell's value still counts: a rise is written through, a fall is looked up again.
- Upload: up to 16 rectangles round the clusters of changed cells (`Dirty`), not one box round everything.
- A frame takes at most 1024 changed cells (`SUN_GROUND_BUDGET`, `Work`; the row it ends in is finished); the rest of a noted box waits for the next frames, oldest first, so a reveal of the whole map is followed a few frames behind the refresh instead of costing more in one frame. The maps always agree with the heights taken so far.
- Built whole only for a new map (the map's width changed), a height beyond the maps, or more than an eighth of all cells different in one box (a new game on the same map); a `[SUNSHADOW] maps built whole` line in the debug log records each.
- With "Sun shading" off nothing is done; the maps catch up when the shadow is next used.
`tests/sunshadow` checks the maps against the whole builders (`Build_Fine`, `Build_High`, `Build_Reach`) over 400 frames of reveals, hidings, strips and edge cells, that the uploads carry every change, the counts of touched cells for one cell, two cells a map apart and a strip, and the budget.

**The receiver** is a point of the world. A diamond's pixel: its map position, at its cell's height plus the ramp's corner heights (`u_ramp`). A pixel of an extra image (a cliff face, a rock, the raised half of a ramp): where its depth byte puts it, ground row = 32767 - depth, plan position = the iso inverse of (screen x, ground row) with the view offset, height = (ground row - pixel row) x 104 / 12 leptons, the rebuild the light pass uses (3.1).

**The march** (`Horizon_Slope`, `Sun_Horizon_Slope` in `fs_gputerrain.sc`) goes from the receiver toward the sun over the fine field for the steepest slope (field - own height - bias) / distance: 16 samples, the first 10 from 64 leptons out in 176 lepton steps (6.4 cells), each later one 1.25 times farther (24.6 cells), then 3 halvings round the best sample. At most 23 fetches of one texture; the reach map below ends most marches early or before they start. The cover is smoothstep(1 - SOFT, 1 + SOFT, slope x tan) and the colour is scaled by 1 - darkness x cover, never below 0.35. The edge is sharp at the foot and widens with the distance from the cliff.

The fine field has the ground in the notches of a diagonal cliff line inside the cliff (the line cuts the staircase's corners). A receiver whose own place reads higher than itself plus the bias counts no sample until its ray has come out (the field fallen to half the depth the receiver began at, or to the bias): on the sun side of a cliff it is lit, notch and all. If the ray is still inside after two samples (0.94 cells) the receiver is in that cliff's shade (`MARCH_BURY`, `BURIED_SLOPE`). The same rule gives contact at the foot of a straight wall the sun is behind.

An exact test against the neighbour cells' own heights was tried in a model and dropped: the tile data's truth is a staircase, so every second wall of a diagonal cliff that faces the sun threw a sliver into its notch and a shadow's far edge wobbled by 0.3 cells.

**The reach map** (`Build_High`, `Build_Reach`, `March_Limit`; the texture's G channel, one value per cell). For each cell: the highest ground of the five by five cells round every cell on the way to the sun, 27 cells out, less what a shadow's upper edge loses over that distance at the longest stretch allowed for (`REACH_STRETCH` 1.5; the hour table's longest is 1.3), with three cells of slack. It is the height under which a receiver in the cell can be in shadow at all. The shader's first fetch reads it with the field: a receiver at or above it less the bias returns at once (open ground, plateau tops: 52 percent of the test's receivers), and for the rest it bounds the distance the march need look (a four level cliff ends the noon march 4.5 cells out, 7 samples instead of 16). It is kept current with the fine field (above). The test compares every skipped or shortened march with the whole one.

**Faces** (`Face_Cover`, `Sun_Face_Cover`). For a pixel of an extra image the downhill direction of the fine field (differences half a cell to either side) is the way its wall faces, and the field half a cell in front and behind gives the low and the high ground. A pixel between the two, where they differ by two levels (`WALL_LO` 130 to `WALL_HI` 190 leptons), is a face. It is in its own shade when the wall is turned from the sun (smoothstep from `FACE_LIT` 0.10 to `FACE_DARK` -0.12 of the outward direction on the sun direction), at `FACE_SHARE` (1) of the hour's darkness, and it takes other cliffs' shadows at its own height from a point `FACE_PUSH` (0.4 cells) in front of its wall, so a shadow that crosses a face climbs it and stops where the sun reaches over. Because the direction is the fine field's, both walls of a staircase take the cliff line's side: a cliff that looks at the viewer is lit as a whole. Any other pixel of an extra image (a rock above the top, rubble at the foot, the raised half of a ramp) is shaded as ground at its height.

**Bridge heads.** The extra image of a bridge head tile (tile sets `BridgeSet` and `TrainBridgeSet`: deck edge, rail ends, concrete abutment) stands on the cell border in its depth bytes exactly as a cliff face does, and its rail end is painted lit 100 to 170 leptons below the deck, so no height tells the rail from the wall under it. As a face it was shaded where it is turned from the sun: a dark nick 8 x 10 px on the rail of arivruns' bridge (found in review). Such an image now carries kind 35 (`GpuGroundLook::BRIDGE_PIECE_CODE`) and takes no shade of its own; other cliffs' shadows fall on it as on the deck, at the height of the ground behind it (`Face_Cover`'s `piece`). The cost: an abutment wall turned from the sun keeps the art's light while the rock faces beside it are in shade (most of it is hidden by the bridge).

**Falling water** (fallshade-1501, wave 1500). A waterfall's falling water is the extra image of the fall tile's low cells, so it was shaded as rock: its own face shade where it is turned from the sun, other cliffs' shadows with the cliff outline's hard edges. The pieces with water painted on them are now told apart by tile set (`gputerrain.cpp` `Water_Piece_Tile`: the four waterfall sets of `[General]` WaterfallSouth/East/North/West; outside the snow theatre also `WaterCliffs`, `WaterCaves` and the water slopes, file `WSLOPE`, which no key names). Their diamond and extra image carry `GpuGroundLook::WATER_PIECE_CODE` (48) above kind 0 or `KIND_FIRST`, a shore diamond `SHORE_FALL_CODE` (37) in place of 33, each plus the ends of the piece's run along its wall (below; `sunshadow.h` `Fall_Piece_Code` 48 to 63, `Fall_Shore_Code` 37 to 44); the shader takes the offset off again. Inside such a piece the water is found by the art's unlit colour (the colour table's unlit row): `Fall_Likeness` (temperate: bright, luminance 0.30 to 0.45, and not brown, (r - b) / sum up to 0.08; snow: bright, less blue and greyer than ice), averaged over 15 taps round the pixel, 3 across 2 px apart and 5 down 5 px apart (falls are painted as vertical streaks), then smoothstep 0.30 to 0.65 (`Fall_Water`). Palette indices do not work: falls and cliff rock share most of them. On water an upright pixel takes no shade of its own, and other cliffs' shadows at 0.55 of their darkness, averaged over three marches 0.3 cells apart along its wall with an edge three times as wide (`Sun_Fall_Cast`). A water piece's diamond, and water churned at a fall's foot (the water field's churn), take shadows the same way, so the foot band of an east face is light under the falls; a diamond looks at its art only where the widest edge can reach. Fix round (wave 1500 review): a diamond reads its 15 taps 5 across 3 px apart and 3 down 5 px apart and weighs them gently (smoothstep 0.15 to 0.85, `Fall_Diamond_Weight`), so the lighter cast eases over the art's rock/water border in steps of a fifth instead of switching at one tap column; in the snow theatre a diamond's art is not read at all (snow and ice passed for foam pixel by pixel and mottled the foot band), only the churn and the shore's blue count there. Where a run of water pieces ends (the next cell along the wall is no water piece, `gputerrain.cpp` `Water_Piece_Ends`: the wall's axis is the one along which the neighbours' heights step least) the lighter cast fades in from that side, over 12 px of an upright image and half a cell of a diamond (`Fall_End_Fade`), so the rock beside keeps the full cast and the change has no straight edge at the tile's border. Falling water drops 0.6 of its face slope from the G-buffer normal, so lamps light the spray from every side. The rock of the same pieces keeps its shade; the averaged weight leaves no seam. In the snow theatre the cliff/water pieces' ice is as bright as foam (mean likeness 0.5), so only the falls are water pieces there (without the snow water masks below). Cost at 3840x2160, zoom 1, noon: GPU stage +0.03 ms (mutants falls, against the lane's base) and +0.07 ms (seismic falls); frame time not measurably different (`progress-fallshade-1501.md`). Constants `FALL_*` in `sunshadow.h`, test `Test_Falls`.

**Snow water masks** (snowfalls-1601, wave 1600). In the snow theatre the art cannot tell foam from ice by colour, so each piece that may paint water on a cliff or ramp has a hand-made mask: `snowwater_<tile file>.png` in EXPAND99.MIX (48 files: W-a-, W-b-, W-c-, W-d- 01..04, WCliff01..28, WSLOPE01..04; source `game-src/EXPAND99`, made with `modernization/tools/watermask`). A mask is laid out as the tile's pieces stand together (each diamond at (X, Y - 12 Height), each upright image at (ExtraX, ExtraY - 12 Height), less the smallest corner) and each pixel is one of four colours: white foam and falling water, blue (0, 70, 255) open water, cyan (0, 220, 220) ice and snow, brown (150, 80, 20) rock; transparent outside the art (`code/watermask.h`). They are read on the game thread when the theatre is set up (`gputerrain.cpp` `Water_Masks_Read`, debug line `[WATERMASK]`). A snow tile whose mask has water is a water piece, one whose mask has none is not (the frozen falls W-a-01 and the 28 cliff/water pieces, which paint frozen water), and a fall with no mask file is one as before. Each image of such a tile is placed in the tile atlas with its mask classes in the rows below it (twice its height; 255 throughout when the tile has no mask file), and the shader's `Fall_Water` then counts open water and foam among its 15 taps in place of `Fall_Likeness` (`Fall_Mask_Code` < 255). That weight takes the own shade off and lightens the cast on upright images exactly as in temperate, and a diamond's weight comes back for the snow theatre through the mask (only the churn and the shore blue without one), so the pool at the foot of a snow fall takes the lighter cast. Temperate is unchanged: its masks are not read (bench frame identical to the base). Without the mask files the snow theatre draws as before. Cost at 3840x2160, zoom 1, noon (icemust falls): GPU stage +0.01 ms against the lane's base, within the spread (`progress-snowfalls-1601.md`). Tests `tests/watermask`.

**Water** takes the shadow on its base colour, before the water layers, at the water cell's height.

`tan` is `CLIFF_TAN` x stretch. `CLIFF_TAN` is 1.8: with the wall on its border a four level cliff's shadow is at half strength 2.0 cells from its foot at noon and 2.7 at dawn and dusk, the reach of 26.12.0 and of the stock shapes (2.4 on the ramp-shaped heights of 26.12.0 gave the same). A face the sun grazes from behind shades a band about 0.45 cells wide at noon.

The heights are the ground channel of the light pass's occluder map: ground only, shroud and off-map cells 0, refreshed 8 rows a frame. Structures are not in it: their painted frames are the building shadow. Shrouded cells cast nothing, so the shadow of a newly revealed cliff appears within 64 frames. A step of one level casts nothing (`BIAS` 96 leptons against a level of 104); the stock slope shadow shapes are still drawn.

`IsometricTileTypeClass::Draw_Shadow_Caster` skips the cliff shapes while `GpuTerrain_Sun_Shadow_Casts()` (state on, true colour, GPU sprite recording).

### 27.4 Objects in a cliff's shadow

`Gpu_Sun_Shade_Begin` (tactical.cpp) runs the same march on the CPU (`SunShadow::Sprite_Deficit`, same constants, the fine map's CPU copy from `GpuTerrain_Sun_Fine`) at the object's ground point and its cell's height, round each unit, infantryman, aircraft and building. `GpuSprite_Set_Sun_Shade` puts the share in the thirteenth sprite data texel (x); `fs_gpusprite.sc` multiplies opaque true-colour records by 1 - x. Strength: `SPRITE_SHARE` (0.8) x the hour's darkness. One value covers the whole object: a long building straddling a shadow edge is shaded as a whole.

An object in a cliff's shadow has its painted shadow weakened by the same value (x / (0.8 x darkness) is the cover at the object's ground point), so the ground under it is not darkened twice. It is one value for the whole painted shadow, which is wrong in both directions at a shadow's edge: the part of the painted shadow that lies on lit ground past the cliff shadow's edge is weakened too (a tower at the edge: its shadow on lit ground went from luminance 54.0 to 58.7, lit ground 112.5; an object wholly inside loses that part altogether), and an object in the sun whose painted shadow reaches into a cliff's shadow still darkens that ground twice. Right would be the larger of the two covers at every pixel. That needs the cliff cover at each painted shadow pixel: the fine map and the march in `fs_gpusprite.sc` (sampler 13 is free there), the view offset and the sun shadow uniforms for every sprite batch, and the ground height of every shadow record (the depth target is bound while the world is drawn, so the pixel's place cannot be read back from it). Not built; put to the owner (progress-shadow-1282, question 5).

### 27.5 Painted shadows with a soft edge (structures since 26.12.0; every caster since wave 1300B)

A structure's shadow is the painted shadow frame of its SHP (the second half of the frames), drawn as a darkening record. Its outline is right for the engine's one sun direction, and it takes the hour's darkness and length from the same state as the cliffs. A cast from heights was weighed twice (1273, 1282) and not built: the heights know a structure as a box per foundation cell, so a Hand of Nod, an Obelisk, a radar dish or a light post would throw slabs, the fault the owner named in the cliffs. With a sun that never turns the painted outline is the outline a cast would have to reproduce.

- `GpuSprite_Set_Cast_Shadows(on)` (`gpusprite.h`) arms it each frame with the sun shadow state. Since wave 1300B every darkening record of the world made while it is armed takes the soft edge (`SpriteRecord::SoftShadow`): vehicles (SHP frames and voxel shadows; a voxel shadow is always an 8-bit atlas image, because `Gpu_Voxel_Record_Ok` refuses a darkening GPU voxel job), infantry, aircraft, trees, walls and other overlays, structures. Never an interface record, a cloaked one or a TC32 one (TC32 shadows go through their own record path and keep a hard edge). The record takes the thirteenth data texel's z = 1 + the caster's height above the ground (leptons), its image size in the ninth texel's w and a 6 px margin on every side. `GpuSprite_Cast_Shadow_Begin` and `_End` still stand round a structure's draw (`CastSoft`, used only by the count).
- `GpuSprite_Set_Shadow_Lift(leptons)`: tactical.cpp sets `Get_Height_AGL()` round each unit, infantryman and aircraft it draws (0 after), so an aircraft in flight, a jumpjet or a falling unit has a soft shadow all round.
- `fs_gpusprite.sc` `Shadow_Soft_Cover`: the cover of a pixel is 9 taps of the shadow mask (the hour's lengthening included) on a radius r = clamp(min(run / 4, 1.25) + 0.067 x run + 0.008 x lift, 0.5, 4.5) px (`sunshadow.h` `Penumbra_Px`), where run is how far the shadow has run from the caster along the painted direction (`Shadow_Run`, sampled every 4 px, also on the lines 4 px to either side so the pixels just outside the edge agree). Half a pixel at a foot (a one pixel antialiased edge), about 3.3 px at the end of a vehicle's 30 px shadow, 4.5 px under an aircraft at flight height. All sizes are pixels of the art, so the edge scales with the zoom.
- Doubling: a vehicle draws one shadow record (its voxel shadow layer, `ShadowIndex`; turrets cast none of their own), an infantryman or SHP unit one frame, so no caster's shadow is split into records whose soft edges could meet in a light seam. Shadows of two objects that overlap darken twice, as in 26.12.1 and the stock game.
- Log: `[GPUSPRITE_SHADOW] frames=N soft painted shadows drawn=M over the window (armed yes|no)` every 256 frames.
- Not covered: TC32 art, a unit standing in a building's shadow (not darkened).

### 27.5a Bridges (wave 1300B)

An elevated span is not in the ground heights: the cells under it keep the water's or the gorge floor's height, and the deck is an overlay drawn `BRIDGE_CELL_HEIGHT` (4 levels, 416 leptons) up. A deck in the height field would be a wall down to the water (no light under the span, the light pass's own occlusion changed), so the sun shadow takes spans as slabs beside the heights.

- **Geometry** (`sunshadow.h` `Deck_Cover`, `fs_gputerrain.sc` `Sun_Deck_Cover`). The cells an intact span covers (`CellClass::IsUnderBridge`: the four cells across each deck overlay, road and rail alike) hold a slab from the deck top (cell height + 416) down `DECK_THICK` 280 leptons (the girder the art paints, about 30 of the 48 pixels of the deck's side); the 136 leptons under it are open air. A receiver below the underside (by `DECK_BIAS` 16) takes the slab's shadow: the ray toward the sun lies at the slab's height over [(underside - z) tan, (top - z) tan], that stretch widened by `SOFT` of its distance at both ends, and the cover is the share of `DECK_SAMPLES` (4) samples of it that fall on the deck's footprint. A ray that passes under the span finds no deck: the sun reaches the water under the side of the span that faces it, about one cell in at noon. The far edge softens with the distance. Ground cover is the larger of the cliff march's and the slab's; a face pixel takes both at its pushed point; a bridge head image (kind 35) takes no slab shadow. The deck, its rails and the bridge heads stand at or above the underside and never take the shadow of their own span; a unit on a deck is tested at deck height (`Sprite_Deficit`'s lift, `obj->IsOnBridge`).
- **Where it shows.** The sun lies to map (-0.25, +0.97), so a span's shadow falls about three cells to map north at noon. The deck is drawn 48 px up: a north-south span's shadow shows as a band beside its lower right girder, about where the deck's painted shadow frame was; an east-west span's falls mostly behind its own deck and girder, and what shows is a band along the far rail and the lit water under the near side.
- **Data.** `s_sunOcc` (sampler 12) stays RG16 and gains a second page below the first (`gputerrain.cpp` `Sun_Tex_Rows`; arivruns 1536 x 3184 texels, 19.6 MB on the GPU, was 9.4). The fine page keeps the fine field in R; its G is now the larger of the reach and the deck reach, so one fetch still tells open ground beside neither a cliff nor a span. 112 guard rows under it repeat its last row, so a march past the map's far edge reads what the clamp gave it before. The deck page: R = 1 where an intact deck covers the cell; G = the deck reach, the highest deck within `DECK_REACH` (10) cells toward the sun over the five by five round each sample (`Ground::Deck_Reach_Cell`). `u_sunPage` places the pages. A first build put the deck data in B and A of an RGBA16 texture; the march then read 8 bytes a sample instead of 4 and the arivruns river view's GPU stage rose by about 0.15 to 0.25 ms (minimums of runs on a busy computer), so the deck data moved to its own page and the march reads what it read in 26.12.1. Near a span the march may look farther (the deck reach lifts G), and a receiver there makes one more fetch for its deck top.
- **Changes.** tactical.cpp keeps the cells any span covers or covered (`IsUnderBridge || WasUnderBridge`, found by the light pass's row refresh) and checks them every frame: a cell's deck top, or 0 when the span is down or the cell is under shroud. A change goes to `GpuTerrain_Sun_Deck` and `SunShadow::Ground::Note_Deck`; `Work` takes deck notes after the ground cells, one deck cell for 16 cells of `SUN_GROUND_BUDGET`, updates DeckHigh round the cell and the deck reach of the cells whose samples meet a changed DeckHigh cell, and marks the cells for the upload. A destroyed three-cell span: 12 deck cells in one frame, a few hundred cells uploaded. A new map or a loaded game notes every deck again (`Reset_Decks`).
- **The deck's painted shadow** (the second half of the BRIDGE1/2, RAIL_BRIDGE1/2 frames, `CellClass::Draw_Overlay_Shadow`) is not drawn while `GpuTerrain_Sun_Shadow_Casts()`, as the stock cliff shapes are not.
- **Bench keys** (`viewdiag.cpp`, bench only): `BridgeHit=<frame>:<x>:<y>` damages the bridge at that cell until a span falls (`Map.Damage_Bridge`), `BridgeRepair=<frame>` repairs it from that cell (`Map.Repair_Bridge`).
- Not covered: a receiver lower than the ground under the span by more than `DECK_REACH` allows; two spans at different heights within ten cells of each other along the sun (the higher one's reach is used for both); low bridges (they lie on the ground).

### 27.6 Tuning constants (`sunshadow.h`)

| Constant | Value | Meaning |
|---|---|---|
| `CLIFF_TAN` | 1.8 | Shadow length per unit of height at stretch 1 |
| `DARK_NOON` | 0.5 | Darkness of a painted shadow at noon (default of the state) |
| `MARCH_START`, `MARCH_STEP`, `MARCH_LINEAR` | 64, 176, 10 | First samples toward the sun, leptons |
| `MARCH_GROW`, `MARCH_STEPS` | 1.25, 16 | Later samples each this much farther; samples in all (24.6 cells) |
| `MARCH_REFINE` | 3 | Halvings round the best sample |
| `MARCH_BURY` | 2 | Samples after which a receiver still inside a cliff is in its shade |
| `BIAS` | 96 | Leptons an occluder must stand above the receiver (a level is 104) |
| `SOFT` | 0.1 | Half width of the shadow edge, in units of the threshold slope |
| `FINE`, `CLIFF_STEP` | 4, 200 | Fine values per cell and axis; height range from which the field holds a wall |
| `REACH_STRETCH`, `REACH_CELLS`, `REACH_SLACK`, `REACH_MARGIN` | 1.5, 27, 3, 1.5 | Longest stretch the reach map allows for; cells it looks toward the sun; cells of distance it forgives; cells added to the march limit |
| `WALL_LO`, `WALL_HI` | 130, 190 | Height difference across an upright pixel from which it is a face |
| `FACE_REACH`, `FACE_PUSH` | 0.5, 0.4 | Cells to either side for a face's low and high ground; cells its ray starts in front |
| `FACE_LIT`, `FACE_DARK`, `FACE_SHARE` | 0.10, -0.12, 1 | Sun share of the outward direction at which a face is lit, and in shade; share of the darkness it takes |
| `FALL_CAST`, `FALL_SOFT`, `FALL_SPREAD`, `FALL_FLAT` | 0.55, 3, 0.3, 0.6 | Falling water and a churned pool: share of a cast shadow's darkness; edge width in units of `SOFT`; cells along the wall the cast is averaged over; share of the face slope dropped for the lights |
| `FALL_WEIGHT_LO`, `FALL_WEIGHT_HI` | 0.30, 0.65 | Mean likeness of the 15 taps at which a pixel begins to be water, and is water in full |
| `FALL_DIAMOND_LO`, `FALL_DIAMOND_HI`, `FALL_TAP_DX_DIAMOND` | 0.15, 0.85, 3 | A diamond's weight (lighter cast only): mean likeness at which it begins and is full; tap spacing across (5 taps) |
| `FALL_END_PX`, `FALL_END_CELLS` | 12, 0.5 | How far in from an open end of a run of water pieces the lighter cast reaches full: pixels of an upright image, cells of a diamond |
| `SPRITE_SHARE` | 0.8 | Share of the darkness an object in the shadow takes |
| `FACTOR_MIN` | 0.35 | Lowest terrain scale |
| `DECK_THICK`, `DECK_BIAS` | 280, 16 | A span's slab below its deck top; how far below its underside a receiver must lie to take its shadow |
| `DECK_SAMPLES`, `DECK_REACH` | 4, 10 | Samples of the deck footprint along the ray; cells toward the sun the deck reach looks |
| `PENUMBRA_MIN`, `PENUMBRA_FOOT`, `PENUMBRA_RUN`, `PENUMBRA_LIFT`, `PENUMBRA_MAX` | 0.5, 1.25, 0.067, 0.008, 4.5 | Painted shadow edge radius: at a foot; the first stretch's cap; px a px of run; px a lepton of the caster's height; widest |

Painted shadows (`gpusprite.cpp`, `fs_gpusprite.sc`): margin `CAST_SHADOW_MARGIN` 6 px; edge radius `Penumbra_Px`.

Cost, measured in the bench at 3840x2160, zoom 1 (3400 x 2064 world pixels), noon, 900 frames, three runs each of 26.12.0 and this build in turn, while other agents were building and running on the computer (frame times spread by 20 percent between runs of one build; the GPU stage is steadier). GPU stage, median of the three runs' medians: terrace 3.636 ms before, 3.627 after; arivruns river view (a river between cliffs) 3.933 before, 4.135 after (+0.20 ms: water and faces take the shadow now). Frame time, median of the three runs' means: terrace 12.48 ms before, 12.17 after; arivruns 13.46 before, 12.90 after. Without the reach map the same views cost 3.83 ms and 4.25 ms of GPU. CPU: the occluder update stage (`light_occ`) 0.055 ms before and 0.058 after on terrace, 0.064 and 0.064 on arivruns. Those runs watch as an observer, who sees the whole map from the first frame, so no ground changes in them; the cost of ground changes was measured in the fix round with the local house playing (shroud real), arivruns, 3840x2160, zoom 1, three runs each of 26.12.0, the first build and the fix in turn. New stage `sun_maps` (noting, the frame's share of the work, the upload). Reveal of the whole map at frame 2, the 64 frames after it: `light_occ` mean 0.05 ms and at most 0.23 in 26.12.0; 0.75 and at most 2.8 in the first build (4.1 under load); 0.05 and at most 0.24 with the fix, plus `sun_maps` mean 0.10 and at most 0.40. Ten units driving into the shroud, frames 100 to 900: `light_occ` at most 0.26 ms in 26.12.0, 1.28 in the first build, 0.29 with the fix, `sun_maps` mean 0.002 and at most 0.10. First frame of a game: `light_occ` 2.7 ms in 26.12.0, 54 to 56 in the first build, 2.7 with the fix plus 2.1 of `sun_maps` (the whole build and the 9.4 MB upload). Observer runs with the fix: `sun_maps` 0.000 ms mean, 0.001 at most.

Wave 1300B (bridges, soft edges for every caster), 3840x2160, zoom 1, noon, 900 frames, 94e35394 and the lane in turn, three runs each, on a machine other agents were loading with GPU work (runs of one build spread from 3.5 to 16.7 ms of GPU stage). Undisturbed runs (the minimum): arivruns river view GPU p50 4.224 ms before, 4.074 after, frame body 17.28 and 16.31; terrace with 8 vehicles, 6 infantry, 3 aircraft, structures and trees GPU 3.580 and 3.567, body 14.79 and 13.54. `light_occ` +0.009 ms on the river view (the per-frame check of its 36 bridge cells), `sun_maps` 0.000 mean. The first layout (decks in B and A of an RGBA16 texture) cost the river view about 0.15 to 0.25 ms of GPU (minimums 3.997 -> 4.250, and 4.159 -> 4.293 with the shadow on against 3.906 -> 3.837 with it off) and was replaced by the two-page RG16 layout (27.5a). All runs in `_triage/progress-shadow-1282.md`.

### 27.7 Left out, and open

A sun that turns through the day (unit shadows do not turn either); structure shadows cast from heights (27.5); cliff shadows on trees, overlays and Tiberium; ramp shadows from the march; a unit in a building's shadow; the cases listed at the end of 27.5a. Lamps need nothing here: the light pass already traces lamps against the ground and structure heights (16.1).

Tests: `tests/sunshadow` (sun direction; the fine field on a straight wall, a ramp and a diagonal line, and a partial rebuild; the foot line of walls turned from the sun, to it, and grazed from behind and in front; a diagonal cliff's lit notches, shaded notches and straight far edge; length by stretch and height; a terrace under a cliff at its own height; darkness scales; map edge, shroud, one level steps, ramps, a hidden cell; faces by side, above the top, under another cliff's shadow, on a ramp; object shade; the edge without bands; reach; uniform packing; the reach map against the whole march on seven maps at three stretches, and its partial rebuild; a bridge head's image; `Fine_Cell` and `Reach_Cell` against the plain builders; the maps kept current from changed cells, their uploads and the budget; since wave 1300B a span's shadow beside it, its far end, the lit water under its near side, nothing on its sun side or beside its ends, the band's width, a smooth far edge that softens with the distance, no shadow on the deck, the girder, a bridge head or a unit on the deck, a hover beside it shaded, the stretch, shroud, and the deck maps against a whole build through laying a span within the budget, a span destroyed and repaired, a cell noted twice, a reset, ground and deck changes in one frame, decks noted before the first build, and the upload of one destroyed strip; `Penumbra_Px` at a foot, along a run, under a caster in flight, and within the quad margin). The shader repeats the header's arithmetic and has no unit test of its own; it was checked in bench pictures, with `[Benchmark] EdgeDebug=7` painting the cover alone.
## 28. Headlight beams (lamps-1283, prototype; built, run in the bench)

`[Video] HeadlightBeams` (options row "Headlight beams", group LIGHTS, on by default). In the GPU world view a few vehicles show a short visible beam in the air from each headlamp down to its near pool, like the light tower's cone (blight.cpp), drawn with `GpuPost_Fx_Cone` in the light list with additive blend.

- Types (prototype): APC and HVR (GDI), BGGY and TTNK (Nod): `HEADBEAM_TYPES` in tactical.cpp.
- The cone runs from the lamp (nose at the lamp height) to the smoothed far pool (`track` point 1; the near pool when there is no far one) and is `HEADBEAM_HALF_WIDTH` (0.45) of the near pool's reach wide at its end, 0.6 of that for each lamp of a pair. It turns with the hull because the pools do. The cone shader is brightest at the lamp and gone toward the pool, so the beam reads as a short shaft of light.
- Strength `HEADBEAM_PEAK` (0.55; the tower beam is 0.26 over a beam several times longer; 0.20 was invisible in the bench) x the headlight level x the lamp's on share x the lamp entry's strength, so it shows only at night or in storm darkness and fades with the lamps when the vehicle parks.
- Nothing where the pool lies in shroud or fog, nothing for a cloaked, hidden or burrowing unit (the lamp code returns before it).
- The beam's depth is taken `HEADBEAM_DEPTH_LIFT` (120 leptons) above its points so the ground it lies over does not hide it.
- Cost: one cone per lamp of a lit vehicle of those types in view; no pass, no per-frame walk of its own (it runs inside the existing lamp loop); the type check is cached per lamp entry.


- Wave 1300B (lamps-1283, owner: "Cones are a bit too sharp. We're just trying to give the ground an origin light here."): the beam is now one soft glow per vehicle on the ground, `GpuPost_Fx_Soft_Cone` (fs_worldfx.sc kind 7: Gaussian falloff across with no edge, no dust or motes, rising softly at the lamp and gone by its end). It runs from an apex `HEADBEAM_BACK` (0.35 of the length) behind the nose at ground height to the near pool (track point 0), `HEADBEAM_HALF_WIDTH` 0.85 of the near pool's reach wide there plus the lamp pair's half spacing; strength `HEADBEAM_PEAK` 0.30. A pair of lamps shares one glow, so it is one shape per lit vehicle instead of two. The tower beam (kind 6) is unchanged.

## 29. Limits that follow the base, and low walls in a tower pool (light-1280; built, run in the bench)

Limits. The light lists, the per-tile lists, the glow list (`tactical.cpp Glow_Next`) and the light data texture grow with what a frame holds. The data texture is 1024 x 256 RGBA32F (4 MB) at first and doubles when a frame stages more rows (`lightgrow.h LightGrow::Data_Rows`), up to 8192 rows or the device's largest texture; the shader finds a texel from its index in a float, exact below 2^23 texels. What remains are bounds on a runaway frame: `GPU_LIGHT_MAX` 131,072, `GPU_LIGHT_MAX_PER_TILE` 4,096, `BLD_MAX` 32,768 and `BLD_MAX_PER_TILE` 1,024, `CAST_MAX` 65,536 and `CAST_MAX_PER_TILE` 2,048, `SPILL_MAX` and `MAX_TRANSIENT_GLOWS` 65,536. The shader loops carry the per-tile bounds and stop at the tile's own count. Measured at 3840x2160, zoom 1, on 736 active Firestorm wall sections round 196 powered structures: 11,886 lights, 330 in the fullest tile, 78 data rows, every `[GPULIGHT_LOSS]` counter 0 (26.12.0 drew 7,168 and refused 3,488 a frame). The line now also prints `held=` (rows the texture holds) and the device's largest.

Low walls. The occluder texture's fourth channel (`GpuLight_Low_Occluders`) holds per cell the height of the wall overlay or wall-like structure standing on it, from its art (`Gpu_Light_Wall_Art_Height`, `LightGrow::Wall_Rows`: GASAND 87 leptons, GAWALL 130, NAWALL 121, GAFSDF 43, NAFNCE 165), refreshed with the ground rows (a new wall is known within 64 rendered frames). In the DISC branch of `fs_worldlight.sc` an unowned, non-ground pixel walks its view ray down from `LOW_WALL_MAX` (208) above the ground in five steps; in the first cell whose wall box the ray enters, and whose cell holds the foot of the pixel's art by its depth key (`LOW_WALL_KEY_BACK`, `LOW_WALL_KEY_FRONT`), the pixel lies on that box. It is then lit as an owned body pixel is: the top by the roof rule, the sides by their facing and the bounce, with the ground's steepened apex for all of it. Before, such a pixel was upright art on its frame's bottom row, which put the far half of a section 100 to 225 leptons up and outside the cone. Cost: up to five reads of the occluder texture for pixels that are neither ground nor a known building inside a tower pool's tiles; nothing elsewhere. Bench keys: `[Benchmark] LightDebug=1` (the placement view), `LightTune=a,b,c` (crystal cliff light weight, crystal cliff haze weight, Tiberium plant light gain).

Crystal cliffs: light weight 576 a cell (`CRYSTAL_CLIFF_LIGHT_WEIGHT`), haze weight 256 (`CRYSTAL_CLIFF_HAZE_WEIGHT`); Tiberium plants' light weight x3 (`TIB_FLORA_LIGHT_GAIN`). Veinhole: its sprite fades into the terrain over the outer 0.14 of its diamond (`fs_gpusprite.sc Fx_Source`).

Tests: `tests/lightgrow`.

## 30. Headlight wash, blasts on cliff faces, snow light posts, Light Tower modes (lamps-1283, wave 1400; built, run in the bench)

Headlight wash (owner: the Hover MLRS's headlights looked like "ridiculous" spotlight discs). For the `HEADBEAM_TYPES` (APC, HVR, BGGY, TTNK) in the GPU light pass the two headlight pools are a soft wash: the near pool is drawn in to `HEADWASH_NEAR_DIST` (0.6) of its distance ahead of the lamp and the far one to `HEADWASH_FAR_DIST` (0.8), both `HEADWASH_REACH` (1.45) times as wide and `HEADWASH_NEAR_GAIN` / `HEADWASH_FAR_GAIN` (0.55 / 0.5) as strong. They carry `GPU_LIGHT_SOFT`, which on a POOL now means a smooth bell (`Soft_Profile`) in every Light blending setting and no tower-pool multiply (`Pool_Add`), so they run together into one wash from the nose (the beam's `Start` cut still keeps light off the ground behind the lamp). The pair of lamp glows at the nose is one soft glow, `HEADWASH_LAMP_REACH` (2.2) times a lamp glow's reach at `HEADWASH_LAMP_GAIN` (0.35) of its strength. The kind 7 soft cone (section 28) is unchanged. The per-object weight (`Gpu_Light_Weight`) follows the same bell. Other vehicles keep their pools.

Blasts on cliff faces (owner picture: a blast at a cliff's foot lit the ground to a cell-stepped line and none of the face). Cause: a cliff face's pixels hold the depth key of the cell above (the plateau), so the light pass decoded them about a cell behind the face and below that cell's ground: point lights measured them a cell too far and traced their shadows out through the cliff. Fix (`fs_worldlight.sc`): a terrain pixel (no unit mark, ground or no material, not a building's) that lies more than `FACE_DEPTH` (24 leptons) below its own cell's ground height (`Cell_Height`, the unblended texel of the occluder map's ground-only channel B; not R, which tactical.cpp raises over every structure's footprint, so the bare ground of a light post's or a Light Tower's cell would have been walked a cell out and lit as a raised point: a bright cell diamond at each post's base, found in review and fixed in the wave 1400 fix round) is walked along its view ray toward the viewer, two view rows at a time for at most 24 steps, until it is out of that cell's height; that point (`face_p`) is used for POINT distances, POINT and POOL shadow traces and the material direction. Flashes (every POINT on the FLASH list, `GpuLight_Add`) count height distance at `FLASH_VERTICAL` (0.5), so a blast reaches up a wall. `[GPULIGHT_LOSS]` showed no refused lights or lost tile entries in these scenes (flash demand 2 of 4096): no limit was involved. Still open: at the foot of a snow cliff a blast shows a sawtooth where the lower cells' ground diamonds (which carry the bottom of the rock art) take more light than the face above them; removing the material factor did not change it.

Snow light posts (owner picture, NOD12B: snow and Tiberium bleached to flat white with diamond steps). Not the light pass: the structure's original cell light raises the ground's band above the colour table's row with a level scale of one (`u_cellLight.y`), and those rows are clipped at full. In `fs_gputerrain.sc` (cell light block) such a pixel is now coloured with the band held to that row and the cell tint held to one, borders included (a path's border mixes in the neighbouring ground's colour, which before came from the clipped rows and gave the path a pale fringe), and the light over it is applied at the end through `Lit_Shoulder`: linear up to `LIT_KNEE` (0.3) of the headroom above the daylight colour, then a smooth shoulder that never passes `LIT_MOST` (0.6) of it. Ground not lit past daylight is unchanged. Still faintly visible: brightness steps along cell diamonds inside the lit area; tried and discarded: a cubic B-spline of the cell light field over 4 x 4 cells (no visible change) and taking the light's factor against each cell's own daylight band (brought the cells' shade rows back as facets).

Light Tower modes (Definitive rules): clicking the player's selected Light Tower (`BuildingClass::What_Action` / `Active_Click_With`, ACTION_SELF) or Deploy (`DeployCommandClass`) sends `EventClass::LIGHT_MODE` (appended after `DROP_RELAY`, number 56, `Data.Stance`: the tower and the mode), which steps the light's idle behaviour circle -> sweep -> hold -> circle (`spotlight.h`, new `LIGHT_BEHAVIOR_HOLD` = 4). Circle hunts the nearest enemy as before; sweep swings across the arc in front of the tower and starts from where the beam points; hold keeps the beam where it is. Neither of the latter hunts by itself; scenario spotlight triggers fire in all three. The hover label adds "(sweep)" or "(hold)". The behaviour is the existing saved and CRC'd `IdleBehavior` / `Behavior`, so the save format is unchanged (no stamp). Bench: `[Benchmark] LightMode=<frame>[:<frame>...]` sends the order for each of the local house's towers. Test: `tests/spotlight`.

## Tiberium field glow by density (tibfx-1602, 2026-12-05; layered vapor haze 2026-12-26)

The GPU Tiberium haze is a layered atmospheric density haze (`code/tibglow.h`, `gpupost.cpp`, `fs_haze_splat.sc`, `fs_haze_resolve.sc`).
Each source the Tiberium scan visits (cells by growth, glowing plants, crystal cliffs; weights unchanged) is splatted as a
bell `(1 - d^2)^3` of 18 x 9 samples half size (three cells each way) into an 8 px grid. The sum is divided by `FULL` (the sum
under a field of grown cells, 3619) and mapped through `(1 - exp(-x)) / (1 - exp(-1))`. In `fs_haze_resolve.sc`, that density
drives three presentation-only layers anchored in world cell coordinates and drifting along the match-constant wind axis
(`IonStormClass::Render_Base_Wind`) plus gentle upward buoyancy on `Game_Seconds`:
- a compact ground-hugging core (`lvl^1.85`, 0.05 day / 0.24 night) that keeps the perimeter from reading as a flat halo;
- domain-warped rolling ground mist banks (rotated 3-octave C2 noise, `HAZE_WARP_SAMPLES = 3.0`, 0.85 day / 0.68 night) that break the field border into drifting clouds; and
- buoyant airborne vapor plumes lifted 1.4 samples upward in less-foreshortened coordinates (0.165 cells/s, 1.15 day / 0.52 night) that shear across the lower mist.

Species colours stay unchanged (Riparius mint green, Vinifera / Cruentus cyan blue, red), with whitening lowered to 0.07 on bright
plume crests so dense fields keep their colour instead of washing toward white. On HD crystals (`s_hazeGeom` tag 31), the core
spares 95 percent, low mist spares 80 percent, and airborne plumes spare 45 percent so vapor drifts softly across crystal clusters.
Peak runs from 0.085 by day to 0.46 at full night (screen blend, dithered for 8-bit output, before the shroud and interface). The
classic view's haze (`TibHaze_*`) is unchanged. Tests: `tests/tibglow` (lattice uniformity, edge smoothness, peak bounds,
day/night haze layer contrast, spark counts).

## 31. A structure's lights on its own body (structlight-3007, 2026-12-13)

Owner, 26.12.14: "the flame from the refinery should also light the refinery up ... the other structures light effects
should illuminate the respective structures partially, not just the ground". Cause: the world light pass weighs a point
light by the 3D point each pixel's depth key decodes to; on upright structure art that point is the footprint's ground row
plus the z-shape, not where the art is drawn, so the refinery flame's light (structfx.cpp Add_Lights, FLASH list) added
light to the ground behind the refinery and none to any pixel of the refinery (difference of a burning and a bare frame,
night). The lamp lights keep off every building body by design (lamp lights do not light bodies; a body takes only its
key light, summed from its window lamps), and blinkers, vents, the post panels and the animations without ground light
(NAREFN_C, GASPOT_A, the war factory roof lights) never reached their own structure.

`GPU_LIGHT_OWN_BODY` (1024, POINT; `code/ownbodylight.h`): a light that lights only the body pixels of the building whose
key (ScreenX, ScreenY: the footprint centre across and into the view, as the key light) it carries. Like the key light it
works in screen space: falloff (1 - q)^2 over a circle of Reach x 33.94/256 view pixels round the pixel its (X, Y, Z)
projects to, shaped by the 3 x 3 averaged baked normal against the light standing LAMP_STANDOFF of that radius off the
surface (LAMP_FLOOR 0.55 turned away .. LAMP_PEAK 1.10 facing it, the material wrap), less LAMP_AO of the AO, times the
pixel's body share. No building side or height factor, no material factor, no shadow trace, never units or the ground.
With GPU_LIGHT_LAMP it blends as lamp light (toward the daylight colour, so only at night); without it, a screen add.

What throws one: every animation light of a structure (tower and antenna lamps, beacons, the refinery's top lights, the
Light Tower's marker lamps; at the loop's mean place, following its blink), the Nod War Factory vents and the light post
panels, at the lamp's drawn pixel, reach 384 leptons; per building the 3 strongest (`PER_BUILDING`, then by place). Window
lamps light their body through the key light as before. The refinery flame: a copy of its light on the FLASH list, same
place (the stack's mouth) and reach (2.6 cells), refinery key. Strength, one for all: `OwnBodyLight::SHARE` 0.5 of what the
lamp or flame throws on the ground. Ground light unchanged.

## 32. Tactical flares, landing zones, emergency strobes, and beacon rework (2026-12-23)

Deterministic tactical flares (`code/flarelogic.h`, `code/flare.h`, `code/flare.cpp`), ambient emergency and landing-zone
VFX, the 4x HD `BEACON.TC32` map asset, and the reworked player team map beacon (`code/beacon.cpp`, `code/teambeacon_art.h`)
share a four-way colour hierarchy so illumination, distress, landing zones, and map beacons stay distinct at a glance:

- **Illumination flares** (4600K warm white): parachute canister descending from 760 leptons (`FlareLogic::Illum_Height_Leptons`)
  with a shadowed `GPU_LIGHT_WORLD` point pool (reach 1720 leptons), an additive `GPU_LIGHT_FLARE` star at the burning
  payload, and a glowing canopy/smoke trail drawn in `Flare::Draw_FX`. Burning flares feed `Flare::Light_Boost_At` into
  `BulletClass::Night_Aim_Offset` (`LightCountersNightPenalty`) so night firing accuracy responds to flare light. Deployed
  via `EventClass::FLARE_DROP` (ID 61), `DropIllumFlare`, `SUPER_ILLUM_FLARE` (`"IllumFlare"`), or infantry `FlareType=` /
  `Flares=` INI carry.
- **Emergency flares** (crimson): ground pyrotechnic flare with deterministic sputtering (`FlareLogic::Emergency_Flicker`),
  ground point pool (reach 820 leptons), hot core flare, embers, and crimson smoke. Visible to all players on explored
  ground (`FlareLogic::Is_Visible_To_Enemies`); never leaks shroud. Ambient crash-site road flares (`CAARMY`, `GAOLDCC*`,
  `CABHUT`, crashed dropship/heli debris) and critical-damage or blackout structure emergency strobes are render-only and
  gated by `Options.EmergencyFlares` (`[Video] EmergencyFlares`, Visuals -> "Emergency flares", default on).
- **Landing flares & upgraded `SMOKLAND`** (emerald/amber): `SMOKLAND` (`code/shaderfx.cpp`, `SMOKE_STYLE_SIGNAL`) draws an
  8-lobe cohesive swirling emerald signal plume with base-only under-glow, an LZ perimeter ring, and hovering aircraft
  downwash deflection, paired with a synchronized emerald ground pool in `Flare::Add_Lights`. Active `StartDelivery`,
  Orbital Drop, Dropship, and Carryall drop zones emit matching automatic LZ corner strobes and ground pools.
- **Reworked `BEACON.TC32` & Team Map Beacon**: `BEACON.SHP` (`DropZoneAnim=BEACON`) gains a 4x HD 5-frame Blender-rendered
  `BEACON.TC32` sidecar (`modernization/tools/flares/build_beacon_assets.py` + `pack_beacon_assets.py`, staged to
  `game-src/PCACHE/BEACON.TC32`) synced to a cold xenon dome-tip strobe (`Z + 116`) and ground pool. Player team map
  beacons (`code/beacon.cpp`) use a 1x/2x Blender folding-tripod sprite (`code/teambeacon_art.h`) drawn with crisp opaque
  cutouts on the 1-bit color-keyed `CompositeSurface`, dynamic house-colour dome tinting (crimson double-strobe on urgent
  callouts), FieldHUD callout plate, and additive GPU crown flares submitted via `Beacon_Add_Lights` (allied-only, explored
  ground only).

Persistence and network: `SaveStamps::Tactical_Flares = 0x00026A` (`FLARES` stream + infantry flare count), `EventClass::FLARE_DROP`
(ID 61, `Is_Own_Affair`). Bench hook: `[Benchmark] FlareShowcase=yes` (`code/viewdiag.cpp`, bench-only).
Tests: `tests/flarelogic`, `tests/netpacket`, `tests/saveident` (542/542 passing). Verified visually in isolated night and
day captures (`flares_night2` 89.91 avg FPS / 0.14 ms median GPU, `flares_day2` 68.68 avg FPS / 0.20 ms median GPU, 0
isolation violations).
