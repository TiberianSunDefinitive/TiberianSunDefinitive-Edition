# Time-of-day ground shadows (REVERTED)

> **Status: reverted (Nov 2026).** The user found the system still glitchy and poor-looking,
> so every object shadow is back to the stock OpenTS e7f2596 draw: buildings, SHP units and
> infantry (`TechnoClass::Draw_Object`, plain `Draw_Shape` with `SHAPE_DARKEN`), trees
> (`TerrainClass::Draw_It` / `Editor_Draw_It`), SHP turrets (`unit.cpp`) and voxel
> units/aircraft (`Techno_Draw_Voxel_Shadow`, stock cached `Techno_Blit_Voxel` darken blit; the
> shadow matrix/key still come from the locomotor's `Shadow_Matrix`, so the render-only 128-facing
> smooth rotation applies to shadows as it does to the hull). Removed: `code/shadowcast.h/.cpp`,
> `code/shadowmath.h`, `tests/shadowmath` (and its `add_subdirectory`), and
> `IonStormClass::Render_Sun_State`. The text below is kept only as a record of what was tried.

Code (removed): `code/shadowmath.h` (pure math, unit-tested by `tests/shadowmath`), `code/shadowcast.cpp/.h`
(frame state, light sources, blitter). Hooks: `techno.cpp` (SHP units/infantry/buildings and the
voxel shadow), `unit.cpp` (SHP turret), `terrain.cpp` (trees). Render-only: nothing reads sim
state beyond what the renderer already reads, no sim RNG, nothing saved or checksummed.

## Bug fixed: "shadows turn blue every so often"

The variable-strength darken blitter scaled RGB565 as `((p & 0xF81F) * mul >> 8) & 0xF81F`.
With an 8-bit `mul`, red's product shifted down by 8 lands at bit 3, so the two lowest bits of
`red * mul` fell into blue bits 3..4 and added 0/8/16/24 (of 31) to blue. It depended on red and
on the current strength, which changes with the time of day, so shadows on the red-brown TS
ground flickered blue now and then. The exhaustive test shows the old formula raised blue in
31% of (pixel, strength) cases. Each channel is now scaled separately (`ShadowMath::Darken565`).

## Fixes: detached vehicle shadows, infantry, missing shadows (Nov 2026)

* **Vehicle shadows detached (down-right blobs).** Voxel shadows were *slid* by
  (wanted − authored shadow vector) × `VOXEL_HEIGHT_PX` (8). In the afternoon/evening the wanted
  vector is long (clamped 2.6×) and points east, so the whole hull footprint moved 13–22 px
  down-right, off the vehicle (the test prints the old offset: up to ~20 px). Now nothing is
  translated: vehicles use a one-sided anchored map (`ShadowMath::Footprint_Map`, below).
* **Infantry.** The infantry blob (E1.SHP, `tools/batch12/infshadow.py`: feet on the canvas
  centre, blob centroid ~(+4.5, +4) px, about 14×9 px) falls down-right, not along the building
  art direction, and got the full building rotation with stretch up to 2.6× — a smeared blob
  that could leave the feet. Now anchored at the feet with modest changes (below).
* **Missing shadows.** Sun strength was smoothstep(daylight) × elevation fade × cloud, and 0
  below the horizon. So shadows faded to nothing over the first ~10° of elevation (and earlier,
  since engine daylight ramps slowly), were absent all night unless a strong light was near,
  and `Draw_RLE`/`Draw_Shape_Shadow`/voxel draws skip strength ≤ 0.03. Now a moon and a
  skylight floor keep every caster's shadow at ≥ 25% at all times (below).
* **Soft edges.** Outline pixels of every re-projected shadow are darkened a third less than
  the interior (mask value 2 → `Edge_Mul`), which softens small infantry blobs and the
  nearest-neighbour steps of stretched shadows.

## Caster kinds (`ShadowCasterKind`, `ShadowCast::Kind_Of`)

| Kind | Who | Map |
|---|---|---|
| STRUCTURE | buildings, trees (terrain.cpp) | Rotate the frame onto the sun shadow and stretch 0.35–2.6× about the ground pivot (unchanged). |
| VEHICLE | voxel hull shadows (all `Techno_Draw_Voxel_Shadow` callers: units, aircraft via `Shadow_Point`), SHP unit bodies and SHP turrets (unit.cpp) | One-sided anchored map, turn ≤ 35°, stretch 0.8–1.4×. |
| INFANTRY | infantry on the ground | One-sided anchored map along the blob's own direction, turn ≤ 45°, 0.75–1.4×. |

**One-sided anchored map** (`Footprint_Map(sun_art, want, class_art, …)`): with p relative to
the pivot (hull ground point / feet), pixels on the caster side of the line through the pivot
perpendicular to the class's authored direction u are left exactly where they are; pixels
beyond it get M = I + (v − u)uᵀ (in the ground frame), v = s·rot(turn)·u. The line itself is
fixed, so the map is continuous and the shadow can never detach. turn/s are the sun's change
relative to the authored sun (angle and length of `want` vs `Art_Shadow()`), clamped, and the
turn fades to 0 when the wanted direction nears the opposite of the art (so it never flips
side). At the authored sun it is the identity, i.e. stock. `Draw_RLE` tests the side per
destination pixel (the map keeps the sign of u·p, det = s·cos(turn) > 0).

Considered and not done: re-rendering voxel shadows with a quantised `VoxelShadowLightVector`.
That vector only shifts the projected hull along voxel X (`_voxel.h`), so it cannot turn the
shadow, and putting a light step in the voxel cache key would multiply shadow entries in the
24 MiB arena for little gain.

## Map axes and screen (from `AdjacentCell` and `Coord_To_Pixel`)

screen x = (X - Y)·24/256, screen y = (X + Y)·12/256 − Z lift. `FACING_N` = Cell(0,−1), so:

| Map direction | World | Screen |
|---|---|---|
| North | −Y | up-right |
| East | +X | down-right |
| South | +Y | down-left |
| West | −X | up-left |

Ground frame G = (screen dx, 2·screen dy) undoes the 2:1 foreshortening, so rotations and
lengths there are physical.

## Authored shadows

Measured with `modernization/tools/batch12/shadowdir.py` (trees, GACNST/GAPOWR/NAHAND/GAPILE/
GAWEAP, E1): shadow frames fall **screen right and a little up** (about +0.95 px right, −0.35 px
up per px of caster height). Voxel shadows are also shifted right (`VoxelShadowLightVector`). In
map terms that is a sun in the SSW at ~45°, about 13:00 on the model's sun path. So **at ~1 pm the
re-projection is the identity** and the stock art looks as it did. The old code assumed
"authored shadows fall up-screen", so its scale, flip and lean worked on the wrong axis.

## Sun model

* Day fraction `t` from `IonStormClass::Render_Sun_State` (0 midnight, 0.5 noon). It is a pure
  function of `Frame` and is interpolated between ticks, so it never steps. The 3 s ambient steps
  in ion.cpp only affect the map tint and are not read here.
* Equinox sun path at latitude `LATITUDE_DEG`, with hour angle H = 2π(t − 0.5):
  east = −sin H, north = −sin φ·cos H, up = cos φ·cos H. Sunrise is due east at t = 0.25, noon is
  south at 90° − φ, sunset is due west at 0.75. `up` matches ion.cpp's daylight curve.
* Ground shadow vector = −(east, north)/up, which is cot(elevation) per unit of height. Below the
  horizon there is no sun shadow.
* Re-projection: in G, rotate the authored vector onto the wanted one and stretch along it by
  |want|/|art|, clamped to [`MIN_STRETCH`, `MAX_STRETCH`]. The shadow's width is kept. The result
  is converted back to a 2×2 screen map about the caster's ground pivot. One sun matrix is shared
  by every caster in a frame.
* Results: 7–9 am shadows are long and fall W/NW (screen up-left/up), noon falls N (up-right),
  1 pm matches the stock art, and afternoon/evening falls E (screen right/down-right), getting
  long toward dusk.
* Sky shadow (`ShadowMath::Ambient_Shadow`, tested): three weighted terms.
  * Sun: weight smoothstep(daylight) × elevation fade (smoothstep of sin(elev) over
    0..`SUN_FADE_UP`) × cloud factor clamp(1 − 1.8·cloud, 0.3, 1).
  * Moon: the sun path half a day later (full moon, south at midnight, shadow falls north),
    weight `NIGHT_STRENGTH` (0.32) × (1 − smoothstep(daylight)) × its elevation fade × cloud.
  * Skylight: a short (`SKY_LENGTH` 0.5×) shadow in the authored direction whose weight tops the
    total up to `MIN_STRENGTH` (0.25); it is 0 whenever sun + moon ≥ 0.25 (so clear day = pure sun).
  * Strength = max(sun, moon, 0.25), never lower: dawn/dusk (sun and moon both on the horizon),
    heavy cloud and night all keep a shadow. Night ≈ 0.25–0.32.
  * Vector = weight-blended, length-clamped. Near the horizon a body's shadow length grows from
    the skylight length to its true length with the same elevation fade, so the faint dawn/dusk
    shadow swings smoothly (test: worst change < 0.25 ground units per game minute).
  Cloud is eased 5% per game frame, so it never steps. Darkening = 256 − 128·strength (/256),
  and full strength equals the classic half shadow.

## Night light-source shadows

Lights with Intensity ≥ 250 (LightSources) and light-tower pools (dynamic generic lights ≥ 600)
within reach are candidates, at most 64 per frame, culled to the view. The strongest light near
a caster throws its shadow directly away from the light (G direction of caster − light), with a
length of `0.6 + 1.6·reach` × authored. Strength is power × night. When both sun and light are
present, the shadow vectors are blended by strength. If the blended vector nearly cancels, the
stronger one wins.

## Pivots (ground contact)

* Units, infantry and SHP turrets: draw point = `Center_Coord` pixel = footprint centre.
* Buildings: TS centres building art on the foundation's top corner (`Render_Coord` = Position −
  half cell). `ShadowCast::Ground_Pivot_Offset` moves the pivot to the foundation centre
  (`Center_Coord`), so a rotated shadow stays around the base and not the art centre.
* Trees: pivot = the cell's `Render_Coord` pixel, with `YDrawFudge` and the tiberium-spawn −16
  undone.
* Voxel units: the cached shadow is a flattened hull footprint drawn about the hull's ground
  point (`point` + locomotor `Shadow_Point`). It is never rotated whole and never translated;
  only the part beyond the hull is skewed/stretched (VEHICLE kind).
* Infantry: E1 feet are at the SHP canvas centre (y ≈ +1), which is the draw point, so the pivot
  is the draw point. Airborne infantry (jumpjets, paradrop) keep the stock shadow draw.

## Cost

The RLE frame is decoded to a byte mask, about the area of the frame. Each destination row of the
transformed bounding box is sampled with fixed-point steps and re-encoded as a one-row RLE strip
for `RLE_Blit`, which keeps the stock clipping and Z test. The bounding box is at most a few
times the frame area (`MAX_STRETCH` 2.6; vehicles/infantry ≤ 1.4). An extra O(frame area) pass
marks outline pixels. With the day-night cycle off (`ShadowCastParams::Stock`) the stock blit is
used unchanged. No full-screen passes.

## Tuning constants (`shadowmath.h` / `shadowcast.cpp`)

| Constant | Value | Meaning |
|---|---|---|
| `LATITUDE_DEG` | 45 | Noon sun elevation 90 − 45 = 45°; larger = longer noon shadows, more northward |
| `ART_AZIMUTH_DEG` | 20 | Direction baked into the art (N20E = screen right, slightly up) |
| `ART_LENGTH` | 1.0 | Baked shadow length per unit height (cot 45°) |
| `MIN_STRETCH`/`MAX_STRETCH` | 0.35 / 2.6 | Clamp of re-projected length vs authored |
| `SUN_FADE_UP` | 0.17 | sin(elev) where sun shadows reach full strength (~10°) |
| `NIGHT_STRENGTH` | 0.32 | Moonlight shadow strength |
| `MIN_STRENGTH` / `SKY_LENGTH` | 0.25 / 0.5 | Skylight floor strength and its shadow length |
| `FOOTPRINT_MIN/MAX_STRETCH`, `_MAX_TURN_DEG` | 0.8 / 1.4, 35 | Vehicle anchored map limits |
| `INFANTRY_ART_X/Y` | 4.5 / 4.0 | Measured infantry blob direction (screen px) |
| `INFANTRY_MIN/MAX_STRETCH`, `_MAX_TURN_DEG` | 0.75 / 1.4, 45 | Infantry anchored map limits |
| `SHADOW_CLOUD_EASE`, `CLOUD_DIM` / `CLOUD_FLOOR` | 0.05, 1.8 / 0.3 | Cloud smoothing and dimming |
| `SHADOW_LIGHT_LEN_NEAR` / `_GROW` | 0.6 / 1.6 | Light-source shadow length vs distance |

## Known limits

* Building shadow frames only contain the part outside the body, so rotating them is an
  approximation. Within the footprint it bends; the Z test hides what lands on the building.
* Vehicle and infantry shadows only turn ≤ 35°/45° from the authored direction, so in the
  morning (sun shadows west) they do not follow buildings all the way; they get shorter instead.
* Translucent or remapped shadow draws (cloak stages), non-RLE frames, uncached voxel shadow
  draws (key −1) and airborne infantry keep the stock full-strength blit (present, not modulated).
* Nearest-neighbour sampling: long stretched shadows are a little blocky (edges are softened).
