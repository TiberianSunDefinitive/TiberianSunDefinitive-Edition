# GPU ground shading (2026-11-15)

Status: built, never run, never seen. Everything below was written from reading code and game data; nothing has been judged on screen. GPU world view only (`Options.GpuWorld`, the default), in Modern HD on true-colour frames, the same frames the layered water and wet pavement use. The view-off path is untouched. Render-only: no simulation state, no save or sync change, no simulation random numbers, no GPU read-back, no new art. No switches or INI keys.

All look values are in one namespace: `GpuGroundLook` in `code/gputerrain.h` (class table `GpuGroundLook::CLASSES`, constants below). The shader gets them as uniforms (`u_ground[14]`, `u_gclassA[16]`, `u_gclassB[16]`, `u_grass[4]`, layout in the header comment of `code/shaders/fs_gputerrain.sc`).

## 1. How a tile is classified (CPU, `gputerrain.cpp` `Ground_Class`)

Classes come from game data, per tile, when the frame is recorded:

* Tile set: `IsometricTileTypeClass::TileSetBaseID` of the cell's tile against the theatre INI's `[General]` keys (`isotype.cpp` lines 795 to 997 read them): `ClearTile`, `RoughTile`, `RoughGround`, `ClearToRoughLat`, `SandTile`, `ClearToSandLat`, `GreenTile`, `ClearToGreenLat`, `ClearToPaveLat`, `CrystalTile`, `ClearToCrystalLat`, `SwampTile`, `WaterToSwampLat`, `BlueMoldTile`, `ClearToBlueMoldLat`, `Rocks`.
* Land type: `IsometricTileTypeClass::Land_Type(subtile)` (`isotype.cpp` line 346, from the tile record's own control type). Only clear and rough tiles are ground; water, beach, road, ice, tunnel and rail sub-tiles of any set are never touched. Rock (cliff, rock face) is never touched except in the snow theatre's rock and grey ground sets.
* Name: the temperate "Ground 01 / 02" sets (file names `DES01`, `DES02`, 48 tiles each) have no General key; they are matched by the tile's `Filename` prefix and classed Rough or Plain by their land type.
* The snow theatre re-uses the `SandTile` / `GreenTile` keys for rock and grey ground (`snow` INI: `SandTile = 62` Rock LAT, `GreenTile = 64` Grey), so with `SnowTheatre` those sets are class Rock and the grass classes do not exist there.
* Not classified (left exactly as before): water (own path), wet pavement (own path; dry pavement and every road, bridge, ramp, cliff, shore, tunnel, waterfall, ruin, extra image), and anything else.

The class travels in the terrain instance's surface code, as the water's does: kind `2 + class`, plus the cell (x + 512 y) above the low six bits. Water is kind 1, wet pavement kind 32 (unchanged). The vertex shader already decodes the cell and interpolates the cell position per pixel (`v_texcoord3.xy`), so the per-cell maps are read per pixel with no visible cell grid.

Tile sets in the data (Firestorm temperate theatre INI, `modernization/tools/mix/ini/EXPAND01.MIX__785DAEFF.txt`; the stock TIBSUN copy stops at set 73): clear 0, Rough LAT tile 13, Clear/Rough LAT 14, Sand 33, Sand/Clear LAT 34, Rough ground 35, Pavement 38, Pavement/Clear LAT 39, Green 41, Green/Clear LAT 42, Pavement (LAT) 46, Ground 01/02 31/32, and the Firestorm additions 74 to 81 (below).

## 2. Relief lighting (item 1)

Model: the art's own luminance is a height hint. For each ground pixel the shader reads four neighbours (left, right, up, down) of the tile atlas at the art's own resolution, looks each palette index up in the colour table at the centre pixel's own light band row (so the comparison is within one brightness band), takes the central-difference slope, divides by the local mean luminance (relative contrast, so dark and bright tiles behave alike), and dots it with a fixed light direction on the ground: from up and left (0.55, 0.83), the direction the water's slope shading and the art's shadows imply. Screen y counts as half on the ground (`RELIEF_Y_SQUASH`). Result: `rgb *= 1 + clamp(slope * RELIEF_GAIN, +/-RELIEF_MAX) * class strength * edge fade`. While the "Sun shading" option is on and the frame runs the light pass (`gpu_material_maps.md` section 14; the sprites take the sun only then), the direction is the sun's on the ground instead, toward the light (-0.756, 0.655) (x right, y toward the viewer): from the left and the viewer's side, as the voxel light and the painted shadows have it; gain and limits are unchanged. Built, not run.

* Strength by class (`Relief` column): rough and cracked 1.0; rock (snow) 0.9; clear / rough blend 0.6; crystal 0.5; sand 0.45; clear / green / plain 0.35; grass blend 0.4; swamp and blue mold 0.3; pavement blend, pavement, roads, water, cliffs, shores, markings: 0 (not classified).
* Peak swing: +/-10% of the lit colour (`RELIEF_MAX`), typically a few per cent. It multiplies the lit colour, so the map's light level, fog and shroud darkness are kept and shroud stays black.
* Average brightness and colour: the shade is a signed slope, zero-mean over any texture whose slopes are balanced, and it is multiplicative with no colour shift, so a tile keeps its colour. It is not exactly mean-preserving for a tile whose lit and shadowed slopes are unbalanced; that residual cannot be measured without the art on screen.
* No tile seams, two ways: (a) a tap that would leave the tile's 48 x 24 diamond (the same `Diamond_Half_Span` test the draw uses) returns the centre value instead, so no tap ever reads another tile's art; (b) the effect fades with the number of taps that stayed inside (all four: full; three: half; two or fewer: none), so the outermost art pixel of the diamond edge carries no relief. The edge pixels therefore are just the original art, which is what the neighbouring tile shows too.
* (b) Light pass: NOT done. The light pass (`fs_worldlight.sc`) rebuilds a world position from the world depth target and has no per-pixel normal; the world colour target's alpha is spoken for (unit coverage, water mark 2/255, wet pavement mark 5/255). Getting a terrain normal there needs a second colour attachment on the terrain pass (RG8: relief normal x and y, 0.5 meaning flat) that the sprite pass would also have to write flat over its pixels (otherwise a unit stands on a patch of relief) and that the light pass binds as a seventh sampler; that touches `gpusprite.*` (another agent's files) and the world target set-up. The light pass then adds, per light, `w *= 1 + k * dot(n.xy, L.xy)` with `L` the ground direction from the pixel to the light, scaled by the light's grazing factor `1 - L.z`. Left out for that reason; the shading in (a) is the only relief now.

## 3. Grass (item 2, reworked in b36-grass-shading)

Which tiles are grass. Checked against the art (the extracted tiles under `modernization/graphics/terrain_tiles`, greenness `(g - max(r, b)) / luminance` above 0.10 per pixel):

| Tile set (theatre INI) | Art | Green pixels | Class |
| --- | --- | --- | --- |
| 41 Green: `GREEN01`, `GREEN01A` to `GREEN01G` | dark olive grass with tan flecks | 58 to 82% | `GROUND_GREEN` (grass) |
| 42 Green/Clear LAT: `GLAT01` to `GLAT16` | grass fading into dirt | 4 to 28% | `GROUND_LAT_GREEN` (grass, masked) |
| 0 Clear: `CLEAR01` | bare brown dirt | 0% | `GROUND_CLEAR` (not grass) |
| 14 Clear/Rough LAT `CLAT`, 34 Sand LAT `DLAT`, 39 Pavement LAT `PLAT`, 13 Rough, 35 Rough ground, 31/32 Ground 01/02 | brown, grey, sand | 0% | not grass |

The first version of this section took the clear tile for the temperate theatre's grass and gave it the wind ripples at full weight. It is dirt, so the bands ran over bare ground. Clear and the clear/rough, clear/sand and clear/pavement blends now have grass share 0; they keep relief, tint and soil bleeding, which are plain-ground effects. The Firestorm Clear Crystal LAT (`CYLAT`) is green too, but it is crystal ground (section 4), not grass. Ramps, slopes and ramp fixups of the Green set are not classed and stay as the art.

The grass look is one block in the terrain shader (`fs_gputerrain.sc`: "2. Grass" in the ground block, plus the sway at the top of `main`). Its weight at a pixel is the class's grass share (`GpuGroundClass::Grass`) faded by the ground field. Channel B of `s_tibField` holds each cell's grass share outside the snow theatre (ice in the snow theatre, which has no grass). The weight is `smoothstep(0.5, 1, B)` of the bilinear value, so it reaches 0 on an edge between a grass cell and any other cell and never ends at a diamond's edge. Blend tiles are also masked per pixel by the lit art's greenness (`GREEN_LO` 0.10 to `GREEN_HI` 0.28), so only their green pixels take any of it. The snow theatre has no grass class and the switch is off there.

Wind. All of it follows the director's wind (`GpuTerrainView.WindX/WindY`, the same wind as the cloud shadows, the water and the foliage shear) and the same storm level `_GroundStorm` (ion storm or blizzard 1, 0.6 x rain, 0.8 x dust, 0.75 x the light wind storm `GpuTerrainView.Wind` from `IonStormClass::Render_Wind_Storm`, smoothed over about 90 game frames, `Ground_Step`). The smoothing evens out the wind storm's short gusts; the foliage shear takes the same storm at 0.7. The band phase is integrated on the CPU (`_GrassPhase`) from the render clock, so it holds still while paused and never jumps when the speed changes.

Pieces (values in `GpuGroundLook`, uniform `u_grass[4]` and the older `u_ground` rows):

* Wind bands (kept from the first version): slow bands of lighter and darker green travelling with the wind, bent by noise, under a gust envelope of patches moving with the wind. `GRASS_AMP` +/-4.5% (2.2 x in a full storm), blue 0.7 as much as red and green. Crest shimmer: 3 px noise, +/-3%, drifting; off under Reduce flashes.
* Sway: inside the gust patches the art pixel is read up to one pixel up or downwind, along the wind, with a per-tuft noise offset so the crest edge is ragged (`BLADE_SWAY_PX` 0.95, `BLADE_SWAY_VARY` 0.55). It is zero in a lull (the amplitude is gated by the gust patch), `BLADE_STORM_SWAY` (0.6) more in a full storm and `BLADE_WET_SWAY` (half) less at full wetness. The pixel's depth is its own; the read stays inside the diamond, never lands on palette index 0, and on a blend tile only a green pixel takes a green pixel's place (palette greenness at the base colour row), so dirt never crawls. Reduce flashes: the pixel sway and the shimmer are off; the bands, depth and sheen stay (they are slow).
* Sheen: blades facing the light catch it. The facing term is the relief's own slope toward the light, `(L.x gx + L.y squash gy) / local mean` from the four-neighbour luminance taps of section 2, with the same light vector `u_ground[2].zw` (the sun's ground direction while Sun shading is on, the fixed up-left light otherwise), so the sheen, the relief shading and the lit sides of sprites agree. It is `smoothstep(0.10, 0.55, slope)`, scaled by `0.6 + 0.2 (1 + wave)` so the highlight swells as a gust bends the blades, in a warm light green (1.0, 0.96, 0.72), added as 0.13 x the pixel's own lit luminance (`BLADE_SHEEN`). It is gated by the lit luminance (`LIVE_VIS_LO` to `HI`) so shroud and darkness never glow, and cut by 75% at full night (`BLADE_SHEEN_NIGHT`).
* Depth between tufts: the pixel's luminance against its four neighbours' mean. Darker pixels (the gaps between tufts) darken by `BLADE_DEPTH` (0.14) times the shortfall, brighter ones lift by `BLADE_CREST` (a third) of that, capped at +/-`BLADE_DEPTH_MAX` (10%). It fades over the last art pixel of a diamond's edge like the relief.
* Wet: with `u_water[14].w` (surface wetness 0..1 from `IonStormClass::Render_Surface_State`, so it dries after rain) the grass is `BLADE_WET_DARKEN` (12%) darker and `BLADE_WET_SATURATE` (16%) more saturated at full wetness, and its sheen is `1 + BLADE_WET_SHEEN` (2.1 x) stronger.
* Soft blend: the field weight above fades everything toward non-grass cells; the art's own blend tiles do the rest.
* Units, tracks and structures are drawn after the terrain pass and are not touched. Every grass term multiplies the lit art or is gated by its luminance and is bounded (sway clamped to 1 px in each axis, also in a full storm; depth +/-10%; sheen about +13% dry and +27% at full wetness; wet -12%), so a unit on grass keeps its contrast.

Cost (estimates, not measured): grass pixels only (the Green set and the green blend tiles; every other tile pays one comparison). Per grass pixel the block adds 3 noise evaluations (band warp, gust, tuft), 1 field fetch, 1 art fetch for the sway (plus 2 palette fetches on blend tiles) and a few dozen ALU; the relief taps were already there. A full screen of grass at 3840 x 2160 is about 8.3 million pixels: roughly 0.1 to 0.2 ms of GPU on a mid-range card. CPU: none beyond the one class lookup per tile as before, and the field's B channel is filled in the existing rebuild. The frame is CPU-bound, so this fits in the slack; the added code can raise the register use of the whole terrain shader (water and pavement too), and only a capture can say.

Limits: built, not run; the values are first guesses chosen to be restrained. The sway moves art by one pixel, which may read as shimmer in the speckle rather than as blades. Masked blend tiles depend on the palette's greenness. Bushes, trees and other terrain objects are sprites (the foliage shear, `gpu_foliage_veins.md` section 2) and are not touched.

Clumps over this block, the blade layer and trails: section 16.

## 4. Firestorm Tiberium ground (item 3)

What Firestorm added, from the data (`EXPAND01.MIX` theatre INI, tile sets 74 to 81, plus `FIRESTRM.INI`, `RULES.INI`, `ARTFS.INI` searched for goo, slime, ooze, mold, swamp, crystal, flora, fona):

| Set | Name | Tiles | Class |
| --- | --- | --- | --- |
| 74 | Crystal LAT tile (`Crys`) | 1 | Crystal |
| 75 | Clear Crystal LAT (`Cylat`) | 16 | Crystal |
| 76 | Swampy (`Swamp`) | 9 | Swamp |
| 77 | Swampy LAT (`Slat`, water to swamp) | 16 | Swamp |
| 78 | Blue Mold (`Blue`) | 1 | Mold |
| 79 | Blue Mold LAT (`Blat`) | 16 | Mold |
| 80 | Crystal Cliff (`CCliff`) | 6 | untouched (cliff face) |
| 81 | Kodiak Crash | 7 | untouched |

`FIRESTRM.INI` `[TerrainTypes]` adds `FONA01` to `FONA15` (the Fona terrain objects, sprites, flammable no, radar colour green), `BIGBLUE3`, `GAWALL` and `NAWALL`; those are objects drawn by the sprite path, not ground. Ordinary Tiberium staining does not exist as tiles: Tiberium and veins are overlays (`overtype.h` `IsTiberium`, `IsVeins`), whose only ground effect in game is the cell's land type.

Conclusion (a reading, not something the data states): the "tiberium goop" most likely means the Firestorm Blue Mold ground (sets 78 and 79) and the Crystal and Swampy ground beside it, the only new ground that is Tiberium-flavoured. They are classed Mold (full), Crystal and Swamp (about half). Which of the three is what he saw can only be settled on screen; if he meant the Fona objects they are sprites and were left alone as instructed.

Look (`Living` and `Glow*` columns of the class table): wet look (5% darker, 12% more saturated), a slow sky sheen over drifting patches (10% of the pixel's own luminance, `LIVE_SHEEN`), and a glow: two noise layers drifting very slowly (`LIVE_PULSE_SPEED` 0.0035 per frame, a swell of about a minute) make an uneven pulse, added in the class colour (Mold blue (0.40, 0.80, 1.0), Crystal and Swamp green) at 4% of white, 40% of that by day, full at night (`Night` from the director). The glow is the one addition that is not a pure multiply: it is gated by the pixel's own lit luminance (`LIVE_VIS_LO` 0.02 to `LIVE_VIS_HI` 0.08), so shroud (black) never glows and nothing shows in an unlit area. The Clear/Crystal and Clear/Mold blend tiles carry the effect over the whole tile at the class weight (the data cannot separate the infested part), which is a limit. Consistency with the existing Tiberium haze and lights was matched by colour (green; blue for mold), not measured. The Tiberium crystals themselves (overlay sprites) were left alone in this run.

### Liquid goo on swamp and blue mold ground (2026-11-16, b36-tiberium-goo)

The user asked again for "liquid goo effects/sheen shaders" for the tiberium goop. The reading above stands: the swampy and blue mold ground are the liquid ones; Crystal ground is solid and keeps only the wet look and glow. In `fs_gputerrain.sc`, inside the living block and only for ground classes 11 (`GROUND_SWAMP`) and 12 (`GROUND_MOLD`, both keyed by number, noted at the enum in gputerrain.h):

- Thick slow ripple glints: a two-layer value-noise height field in ground pixels (features about 28 px, drifting 0.0012 to 0.0026 noise units per game frame) gives a normal by finite differences (3 px step, gain 14); a Blinn specular (exponent 50) of it against the ground relief light `u_ground[2].zw` (the light the relief shading uses: the sun's ground direction while sun shading is on, else the fixed up-left relief light) and the isometric view vector (0, 0.866, 0.5) lights up the slopes that turn the light to the viewer, so glints drift slowly over the ground. Strength 0.30 times (0.15 + the pixel's lit luminance) times the class's living weight (mold 1, swamp 0.45), gated by the same lit-luminance visibility as the glow, so shroud and unlit ground show none.
- Bubbles: ground cut into 14 px cells; a cell shows a bubble in 20 percent of its cycles (cycle 4 to 9 s from the ground clock), fading in over the first 8 percent of the cycle, swelling, popping as a ring that spreads to 1.25 times its size and fades, with a highlight dot on the relief light's side. Strength 0.30 times (0.2 + luminance), same gate.
- No new uniform and no C++: all values are constants in the shader. The relief light, not the live voxel sun, is used here (`gpu_combat_effects.md` section 16 uses the live direction for the goo shapes drawn over the ground); they point to the same side.
- Limits: the water-and-swamp and mold-and-clear blend tiles take the effect over the whole tile (the data cannot separate the liquid part, as for the glow), so the water half of a swamp shore tile also glints and bubbles. A bubble that straddles the edge of a swamp or mold cell is cut by the neighbouring cell (bubbles are at most about 3 px across, so this is rare and small). Built, not run; the look is untuned.
- Cost: only pixels of swamp and mold tiles pay (three height evaluations of two noises each, one bubble cell, no texture reads); no cost on any other ground.

## 4c. Crystal ground lit at night (2026-11-28, structs-1128; built, not run)

The owner saw the bright green Firestorm crystal ground (tile set `Crys`, tile CRYS01, and the 16 Clear Crystal LAT tiles `Cylat`, CYLAT01 to 16, class `GROUND_CRYSTAL`) go dark at night beside the Tiberium plants, which stay lit. The living glow of section 4 is gated by the pixel's lit luminance, so at night it vanished with the pixel. In `fs_gputerrain.sc`, class 10 now also treats its green pixels like the flora's crystals (`Fx_Flora_Colour`, `gpu_foliage_veins.md` section 4i): the pixel's unlit colour (the colour table's row with a level scale of one, `u_cellLight.y`) replaces the lit one where it is brighter, so the cell's night never dims it; a pulse of 1.2 rad per second, phased by ground position, swings it by 9 percent (1.8 times that at full night); and at night a glow of 0.05 + 0.12 x night of its own colour is added. The mask is the unlit colour's greenness, (g - max(r, b)) / luminance, between `GREEN_LO` and `GREEN_HI` (the grass blend's thresholds, `u_ground[6]`), so the brown soil of the blend tiles keeps its lit look. The level is the Developer page's Tiberium level (`DEVLOOK_TIBERIUM`, clamped to 1), the value that also scales the flora glow, passed in `u_ground[13].w`. No new option, no simulation change. Not seen in game: the unlit row choice and the strength are first guesses.

## 5. Tint variation and bleeding (item 4)

Plain ground only (class `Plain`: clear, green, plain, the clear blends, rough, sand); not on water, pavement, cliffs, Tiberium ground, crystal, swamp, mold, rock or any extra image.

* Tint: world-space value noise at 700 ground px (about 20 cells), two octaves for brightness and one decorrelated for warm / cool, drifting `TINT_DRIFT` (0.00003 noise units per game frame, one feature in about 40 minutes at 15 frames per second). Peak +/-9% brightness (was 6% until 0.2.11; the noise rarely reaches its extremes), plus a broader layer at about 2,400 ground px (0.29 x the wave number, 0.6 x the swing) so whole fields do not repeat; both scale with the Developer page's Ground variation (gpu_lighting.md section 20.6), peak +/-3% red-up-blue-down. No repeat (hash noise, world position), no cell grid (per pixel), still while paused, mean zero. Fades out where the Tiberium field is high.
* Soil near water: the water field's mist channel (1 on water, down to 0 four cells inland, chamfer distance) gives the distance in cells; full dampness out to 0.7 cells, none at 2.4 (`DAMP_NEAR`, `DAMP_FAR`): 8% darker, 8% more saturated at the shore. Needs no new texture; off when the water field is off.
* Soil near Tiberium: the `r` channel of the per-cell ground field `s_tibField` (section 5a), built from the map: 1 on a cell with Tiberium or veins that the player has mapped (`IsMapped`; the overlay is drawn there anyway), falling linearly to 0 at 3 cells (`TIB_REACH`). Sickly: up to 22% desaturated toward a grey with a slight yellow cast (1.0, 1.0, 0.92), 4% darker, shaped by a smoothstep. Kept current by checking 32 rows of the map per frame (row hash) and rebuilding at most every 6 frames when one changed (stamping a 7 x 7 kernel per Tiberium cell, a few tenths of a millisecond of CPU; the uploaded texture is 1 MB). Rebuilt on a new theatre, new game or load (frame counter going back). Nothing is revealed that the game does not already draw: unmapped (shrouded) cells are not in the field and the pixels are black there anyway.

## 5a. Class edges (the ground field)

`s_tibField` is RGBA8, 512 x 512, one texel per map cell, sampled bilinearly at the pixel's map position (texel centre = cell centre): `r` Tiberium proximity (above), `g` the cell class's `Plain` share, `b` 1 on an ice class cell (outside the snow theatre the class's grass share, section 3), `a` 1 on cracked ice. The class bits are read per cell by `Ground_Cell_Class` (the same `Ground_Class` the draw uses, from the cell's `ITType` and `SubTile`; water cells are no class) together with the Tiberium bit, so the 32-rows-per-frame row hash and the rebuild cover them too; a change of theatre forces a full read.

Everything that used to switch on per diamond with the class now fades out toward a cell of another class:
* Plain effects (tint, damp, Tiberium bleed) are scaled by `smoothstep(0.5, 1, g)`. On an edge between a plain cell and any other cell `g` is 0.5, so they reach 0 exactly there; between two plain cells `g` is 1. Before, a clear snow cell beside a shore, cliff or ice cell kept its full 22% Tiberium desaturation and tint up to the diamond's edge, a hard step on the cell grid.
* Ice effects (section 8) are scaled by `smoothstep(0.5, 1, b)` the same way.
* With the field off (`u_ground[11].z` 0) both weights are 1 and each diamond uses its own class, as before.

## 6. Order, gating, costs

* Order in the terrain shader: tile colour (lit) -> relief -> tint -> water damp -> Tiberium sick -> grass (bands, wet, depth, sheen; the sway moves the art read before the lit colour) -> Firestorm ground -> (existing) water or wet pavement layers. All of it is in the terrain pass, under the weather grade, lights, shroud, fog and interface (which are later passes or the presenter); nothing touches the GUI.
* Gating: `_GroundOn = water treatment on (GPU world view, Modern HD, not a compare frame) and true colour`. A parity frame is exactly as before. A tile of no class costs one comparison.
* Shared shader code: `Wc_Noise` from `water_common.sh` (read, not changed). `fs_worldlight.sc` and `water_common.sh` were not edited.

Estimated GPU cost at 3840 x 2160 (estimates from instruction and fetch counts, not measured; the pass covers the whole view, so these apply to ground pixels only):

| Item | Estimate |
| --- | --- |
| 1. Relief (10 fetches, a few dozen ALU) | 0.10 to 0.18 ms |
| 2. Grass (3 noise, 2 sin; shimmer only in crests) | 0.05 to 0.10 ms |
| 3. Firestorm ground (3 to 5 noise, only on those tiles) | 0 when not in view, 0.02 to 0.05 ms in view |
| 4. Tint (3 noise) and bleeding (2 fetches) | 0.06 to 0.12 ms |
| Total, all ground in view | about 0.25 to 0.45 ms |

That is inside the 0.5 ms target on a mid-range card if the estimates hold; they could be 50% off either way, and the larger risk is that the added code raises the register use of the whole terrain shader, which would slow water and pavement pixels too. Only a capture on the card can say. Added CPU: about 16 thousand map cells read per frame for the Tiberium check, and one class lookup per visible tile (set base comparisons and a land type read).

## 7. Limits

* Nothing was run or seen: relief gain, the grass swing, the glow level, the tint and bleed strengths are first guesses chosen to be restrained; expect to tune them on screen.
* Relief reads the art at one band row; where the light band changes inside a tile (shadow edges) the slope there is the art's own, not the shadow's.
* Masked grass depends on the palette: a blend tile whose grass is not green-dominant gets weaker or no ripples.
* The relief fade leaves the outermost art pixel of each diamond unshaded; in a 4K view each tile edge is a hairline of unshaded art, not a seam in brightness.
* Blend tiles of crystal and mold carry the living look across the whole tile.
* The light-pass half of relief (lights raking across cracks) is not done; what it needs is in section 2.
* Veins and Tiberium shown in the field depend on `IsMapped`; a cell mapped but fogged counts (as the overlay does).
* Weather: wind comes from the existing director through the view; a wind of zero length falls back to east.

## 8. Ice (snow theatre)

Classification: with `SnowTheatre`, a sub-tile whose land type is `LAND_ICE` and whose tile is in one of the three ice sheet sets (`Ice1Set`, `Ice2Set`, `Ice3Set`) is class `GROUND_ICE` (kind 16), or `GROUND_ICE_CRACKED` (kind 17) when the cell's `ITType` is exactly the set base plus `ICE_CRACKED` (16, the cracked piece `Crack_Ice` writes). Pieces 0 to 15 are whole ice. Pieces 17 to 63 are the sheet's edge pieces: `isotype.cpp` rewrites their tile type to water when the theatre loads, so their cells are `LAND_WATER`, draw as water (kind 1) and never reach this branch, in this version or the first. `LAND_ICE` sub-tiles of other sets (the ice shore set, which dresses snow-covered land against a sheet, and ice ramps) are no class, as before the ice look existed. The cell's tile type is only read, never written; `Crack_Ice`, `Break_Ice`, `CrackedIce` and the sounds are untouched. Kind 17 is the last slot the shader's `< 17.5` window and the 16-wide class arrays allow.

Look (`fs_gputerrain.sc` section 5 of the ground block, values in `GpuGroundLook::ICE_*`, uniform `u_ice[3]`), all multiplying the lit art and all scaled by the ice weight `smoothstep(0.5, 1, b)` of the ground field (section 5a), so the look fades to nothing on an edge with snow or any other class. Runs for both atlas and `TERRAIN_SHEETS` paths, and 4x HD ice relief uses `ice_w` instead of `plain_fade` so native 4x crack relief and `ice_line` stay active. Whole and cracked are blended by `crack_vis = smoothstep(0.08, 0.72, gfield.a)`, never switched hard per diamond:
* Subsurface tint: `rgb * (0.80, 0.93, 1.08)` mixed in by `ICE_TINT` (0.42) times a slow thickness noise (`ICE_TINT_SCALE`); cracked ice deepens it by `ICE_CRACK_TINT` (1.15).
* Water below: a dark-blue seepage ripple of a slowly drifting noise, `ICE_RIPPLE` 0.045; cracked ice shows `ICE_CRACK_RIPPLE` (3.2) times that plus a subtle undermined-slab darkening.
* Sheen: a broad band across the wind direction, drifting with the ground clock, `pow(band, 6)` in (0.85, 0.95, 1.0), `ICE_SHEEN` 0.08 of the pixel's own luminance, boosted in a storm (`ICE_SHEEN_STORM` 0.45), and gated by the lit luminance like the Tiberium glow so it never glows at night or under shroud.
* Cracked ice: dark frigid-water fissures carved into both the art's crack troughs (`g_rel < 0` along `ice_line`) and procedural jagged stress-fracture veins, paired with hairline glints (`ICE_GLINT` 0.28) along fractured crystal rims twinkling slowly with smooth world noise (`Wc_Noise` at 0.006 per ground px). Whole ice: fine dark craquelure (`ICE_CRAQUELURE` 0.055) from ridged noise, times `1 - crack_vis`.
* Relief lighting strength is `mix(0.30, 0.80, ice_crack)` (the `ICE` and `ICE_CRACK` rows of the class table).
* Immediate refresh: `GpuTerrain_Note_Ice_Change` marks the modified row band dirty so `_TibField` and (when ice breaks or grows) `_WaterField` update on the next rendered frame rather than waiting for the rolling row sweep. Dynamic crack/break/refreeze particles, floes, splashes, lights, and hover overlays live in `code/icefx.cpp`.

Fixed in b11 (edge lighting): the first version classed every `LAND_ICE` sub-tile, including the snow-covered ice shore pieces, and called every piece from 16 on "cracked", which made the shore pieces from index 16 up cracked ice. The shore snow then took the blue tint, the sheen (doubled in a blizzard) and a constant per-cell glint of up to 18% with relief 0.8, so the snow round a lake stood 15 to 20% brighter than the clear snow beside it, in whole diamonds. On the sheet, whole ice (pieces 0 to 15) and cracked ice (piece 16) switched treatment per diamond, with a glint phase hashed per cell.

What the fix leaves, because it is the original art: whole ice (piece 0, `ice0101.sno`) is drawn with fine vertical streaks and bright dashes, and cracked ice (piece 16) with a blue-violet crack pattern, so a lake that mixes the two shows streaked regions that stop at cell edges in the classic view too. Clear snow (`clear01`) is smooth and the rough and blend tiles (`ruff01`, `clat01` to `clat16`) are ridged, so the rough patches under Tiberium fields end at cell edges where the map was not blended. Relief strength still steps by class at those edges (0.35 clear, 0.6 blend, 1.0 rough, 0 unclassed); it changes texture contrast, not mean brightness.

Differences from the plan in `_triage/sprite-fx.md` item 7: the thickness comes from a noise, not the water field (the field's `r` is zero on ice because the shore field treats ice as land); the fresh-crack flash and ring glint are not done; the no-sheen-under-snowfall rule is not done (no snowfall uniform reaches this shader); ice floe sprites are not touched. Built, not run: the values are first guesses.

## 9. Cell light blended between cell centres (2026-11-16, b34; built, not run)

The engine lights terrain per cell. `CellClass::Init_Light` gathers the scenario ambient, every lamp in reach (`LightSourceClass::Gather_Cell_Light` at the cell centre) and the level light, `Adjust_Tile_RGB` folds the tint's strongest channel into the brightness, and the cell draws through a drawer (`LightConvertClass`) for its normalised, rounded tint at a shade row from `TileBrightness`. Each diamond therefore had one tint and one level, and lamp light stepped at every cell edge. An invisible green lamp (`INGRNLMP`: `LightGreenTint=1.5`, `LightVisibility=4000`) changes the normalised red and blue by about 3% of full per cell, up to 10% near the lamp, and the brightness by a similar share, so the steps show as diamonds. The rounding of tints to steps of 16 (`Clamp_Tile_RGB` at detail 2, put back on 2026-11-15) adds at most 8/1000 per channel; it is not what makes the grid.

In the GPU world view's true-colour frames the light is now blended between cell centres:
* Every tile is drawn through one colour table, the base drawer's (`TileDrawers[0]`, tint 1000 in each channel, or the common ion tint while an ion storm tints the drawers). The terrain pass uses one table slot instead of one per tint, so the table cannot run out again (`drawers=` in `[GPUTERRAIN_STATS]` stays at 1 in the world view).
* `gputerrain.cpp` `Cell_Light_Note` writes, for every cell whose tile the walk draws, the tint its own drawer applies divided by the base drawer's (1 where they match) and its shade row into `s_cellLight` (RGBA16F, 512 x 512), and its height into `s_cellHeight` (R8, 255 = not written). The values come from the cell as it is that frame, so relights (day and night steps, ion storms, lightning, lamps switching with power) show the same frame. Only the rectangle of changed texels is uploaded.
* `fs_gputerrain.sc` `Cell_Light`: a ground diamond blends the four cells around the pixel bilinearly between their centres. A cell two or more levels above or below the tile's own cell is left out (weight `clamp(2 - |dh|, 0, 1)`), so light does not cross a cliff; a ramp (one level) blends. A cliff face or other extra image takes its own cell's light, as before. The shade is blended too (two band rows mixed). The colour is the base table's colour times the blended tint; where a channel of the base table is full (255) and the tint lowers it, the value is rebuilt from the table row with a level scale of one.
* Where the four cells hold exactly the tile's own values (flat ground, an unlit map, any area of uniform light) the pixel is drawn from the cell's own values with no blend and no noise. On an unlit map with the neutral tint the result is identical to before. On a map whose ambient tint is not neutral, every cell is drawn from the neutral table times that tint, which can differ from the tinted table by one step of 255 in a channel (rounding order).
* Blended pixels get half a step of map-fixed noise before the 8-bit world target (BGRA8), so a slow gradient does not band.
* Parity (compare) frames, the classic view and every object are unchanged: units, buildings, Tiberium crystals, smudges and other overlays keep their cell's own drawer and level. A crater or scorch mark on a lamp gradient can therefore differ slightly from the blended ground at its edges.
* Wet paved diamonds now carry their cell in the instance code, which also corrects the ambient darkening lookup on them (it read cell 0,0).
* The field is cleared (texels to "not written") when the frame counter goes back, jumps more than 150 frames forward, or `Map.MapRect` changes, so a load never blends the edges of the new map with light left from the previous one. The dither is fixed to the map with the same origin flip as the other map-fixed patterns.
* Limits: extra images (cliff faces, shore and rock pieces; about 18% of drawn tiles on FLOAT) keep their own cell's light, so on a lamp gradient they keep a constant tint against the blended diamond beside them (up to half the old step). On maps with `Level` above 0, hills now shade smoothly across one-level ramps instead of per cell. The height weight is taken from the pixel's own cell, so where cells at heights 0, 1 and 2 meet a faint seam is possible.

Cost [E, nothing measured]: CPU, one texel compare and write per drawn tile (about 12,000 at 4K) instead of one colour table lookup per tile, roughly even; no table uploads for new tints. Uploads: none on a steady frame; a scroll or relight sends at most the changed rectangle (about 360 KB for a 200 x 200 cell box). Memory: 2.25 MB on the CPU and 2.25 MB of textures. GPU: ten more point fetches per ground pixel, two more where the light is blended. The 128 MB true-colour table is still allocated at 2048 slots; with this change the world view uses one, so `performance_review.md` candidate 15 (grow on demand) can now shrink it.

Offline check: `_triage/evidence/tiberium-diffusion/diffusion_proof.py` runs the engine's arithmetic for three `INGRNLMP` lamps over a field with a 4-level plateau and draws the old and the new terrain side by side (`old_vs_new.png`, `old_vs_new_greenness.png`, `zoom_cliff.png`).

## 10. Holes at cliff tops (2026-11-19, bug pass R6; built, not run)

Report: on several maps a cell on or beside a cliff top is a black diamond; the original game showed the nearest regular terrain there.

Cause: the map data leaves a spot that no tile covers. Such a cell is set lower than the plateau round it, so its tile is drawn lower, behind the cliff face, and the plateau keeps an empty diamond. Both renderers draw exactly the tiles the map gives them; the GPU tile walk logs no lost tile there (`[GPUTERRAIN_LOSS]` lines: none in any log). The original hid the hole because it never cleared its tile cache: pixels no cell owns keep what was drawn there before, which reads as a copy of the terrain beside it. This project's CPU view paints such pixels black (`Tactical::Render`, full redraw and pan strips), and the GPU world view shows its clear colour.

Change (`gputerrain.cpp`, `Note_Cliff_Backfill`, `Splice_Cliff_Backfill`): for every cell on the height-aware play area whose two upper neighbours, (x-1, y) and (x, y-1), both stand at least 2 levels (`BACKFILL_MIN_STEP`) above it, the walk also draws the flat tile of the higher neighbour (or the other one when that tile is a ramp or has an extra image) at this cell's place lifted to that neighbour's height, through that neighbour's light. All such tiles are drawn before every other tile as one run with no depth test and no depth write, so they show only where no tile, cliff face or object draws. On a proper cliff the cliff art covers them completely. GPU world view only (not on compare frames, not in the classic CPU view). `[GPUTERRAIN_STATS]` gains `backfills=` (diamonds filled on the logged frame) and `first_backfill=x,y` (the first such cell, -1,-1 when none).

Limits: only holes at that spot are filled (a cell lower than both cells above it). A hole whose own tile is transparent art, or one left by a cell set higher than its neighbours, is not. The filled pixels carry no depth, so passes that read the world depth (the light pass, puddles, mist) see background there.

## 11. Blended ground (reworked in latfix-1226; run in game, shots in `bench/results/latfix1226_f1` to `_f6` and `latfix1226_owner1`)

Request: "Lat tiles should be able to blend." Default on (`[Video] BlendGround=`, row "Blend ground tiles"), GPU world view true-colour frames only; compare frames and the classic view are untouched. Presentation only: the map is never written, no simulation random number is read, the noise is a fixed table read by map position.

What the first version (lat-1128, 26.11.5 to 26.11.19) did and why it was removed. It drew every LAT transition piece as the family's plain tile and cross-faded the four cells round a pixel. Two facts of the data broke it, both seen in game on `mutants.map` and `sup_bh_r.map` (the owner's two screenshots):
* The engine re-runs `Fixup_LAT` on every cell at load, so every border of a LAT family is made of pieces, and a piece is mostly clear ground: measured on the art, grass covers about 50 percent of a piece with one clear neighbour, 20 to 35 percent with two, 11 percent of a lone cell. Stamping the plain tile there grew every patch by half a cell or more and turned thin or scattered patches (the rough ground of `mutants.map` is 6,539 pieces against 408 plain cells) into full dark diamonds.
* A family cell with an orthogonal neighbour outside every group (ramps, ramp fixups, cliffs, shores, roads, pavement) kept its piece and took no part in the blend, so a stamped cell beside it ended in a straight cell edge, and a strip of differently drawn ground ran along cliffs, slopes and roads. On hilly maps most cells have such a neighbour.

Four later attempts on the branch were also dropped:
* Reading the art itself at a noise-shifted position bent the painted pieces off the grid, but a shift large enough to dissolve the angular sand and rough pieces folded the art of plain ground into marbled streaks, and the softening that hid the seams blurred whole border zones.
* Reading a per-pixel class mask at a shifted and a scattered position kept the art sharp but left salt-and-pepper fringes, hollow loops in small tufts and a hard tone step. The scatter did that, not the mask.
* Coverage fields at four texels a cell, thresholded after a bend of up to half a cell, gave soft borders but lost everything narrower than a texel: sand and rough patches shrank or dissolved, small islands vanished, tufts became rings, crescents and threads, and outlines turned into smooth blobs. A strong tone drift erased the dark rough patches.

What it does now: the classic picture itself is bent, as a picture of ground groups, and only its borders are redrawn. Every cell still draws the tile the map gives it. Every pixel of the classic mosaic has a ground: a plain tile is its group throughout; a transition piece is its family or clear ground pixel by pixel, as a share measured from the piece's art. The shader reads that picture at the pixel's map position moved by a smooth field of shifts fixed to the map, at four taps a pixel and a half apart, and gives the pixel a share of each group found. So:
* the bend is a smooth map of the plane onto itself, shorter than the features it moves: a patch keeps its islands, its holes and its width, a tuft stays a tuft, and nothing new appears;
* the field of shifts is the curl of a random potential, so it turns ground about without squeezing or spreading it: every patch keeps its area (measured in game 0.98 to 1.02 of the classic area for sand, rough, grass and crystal ground on eight views);
* the cross-fade is centred on the bent classic border (no bias toward either ground) and is about three pixels wide at 1:1;
* a corner of three or four grounds is bent as one picture, each ground taking its share of a pixel, so it is as soft as a border between two;
* a border made of plain tiles without pieces (sand against rough ground) is bent and feathered the same way;
* a pixel that is wholly its own classic ground keeps the classic art, so interiors are the classic picture, rough patches included; at a border the pixel's own ground is drawn with its own art and the other grounds with their plain tiles (one of four, by a hash of the cell), mixed by their shares;
* a fringe pixel of a piece that the bent border has moved away from shows its ground's plain tile, so the painted fringe never shows as a ghost line beside the moved border;
* sand, rough and clear ground are drawn slightly toward the mean tone of the earth round them, within about half a cell of a border only.

Which cells take part (`gputerrain.cpp` `Lat_Tile_Group`, `Lat_Cell_Group`; `latblend.h`):
* Open cells: the clear set and the plain tile or any piece of a LAT family (rough, sand, green; Firestorm crystal and blue mold), land type clear or rough, on the playable map, not water. In the snow theatre only rough snow is a family: the rock and grey slots are left as painted, because their pieces are wide soft fades.
* Not open, drawn exactly as before: ramps and ramp fixups, cliffs, shores, water, the dirt road sets (the sandy tracks are road art, sets 16 to 18), paved roads, pavement and its LAT, the DES ground sets, rough ground set 35, bridges, tunnels, swamp.
* Ramps hold no ground borders: of the 8,628 ramp cells of `mutants.map`, 7,980 of `sup_bh_r.map` and 1,119 of `access.map` none belongs to a LAT family (slope sets and ramp edge fixups only, clear-ground art). A patch that reaches a slope ends in a piece on the flat cell before it.

Share of a piece's pixel (`LatBlend::Piece_Scores`, `Piece_Shares`; `gputerrain.cpp` `Lat_Piece`): from the art alone. Each palette index is scored by the log of how much more often the family's plain tiles use it than the clear tiles do (cut at +/-3); an index neither uses is placed by where its colour lies between the two mean colours. The scores are averaged over the 9 x 5 diamond pixels round each pixel and turned into a share (+/-1.5 is full); half and above reads as family ground. Cached per tile image in a slot of `_LatMaskTex` (R8, 768 x 384, 16 x 16 slots of one diamond, point sampled; slot 0 is all family ground and is what a piece gets when the slots run out).

Other data: `_LatField` (RGBA16, 512 x 512, point) keeps, per open cell the walk drew this frame, the atlas position of its diamond, the mask of its neighbours that are not open with the mask slot above it, and a code (ground class, 16 open, 64 piece, the group from bit 8). `_LatWideTex` (RGBA8, 512 x 512, bilinear; `LatBlend::CoverMap`): the mean coverage of the open cells round each cell (sand, rough, green in r, g, b; crystal above and mold below 128 in a; clear is the rest), for the early out and the tone. Read from the map on a new map, theatre or load, then `BLEND_ROWS_PER_FRAME` 4 rows a frame. `_LatNoiseTex` (RG8, 256 x 256, repeating, bilinear; `LatBlend::Noise_Fill`): the field of shifts, eight texels to a wave, the central-difference curl of eased value noise on a 32 x 32 lattice.

Shader (`fs_gputerrain.sc`, start of `main`, `Lat_Tap`, `Lat_Accum`; `u_latBlend[3]`, `u_latPlain[16]`, `u_latTone[8]`; constants `GpuGroundLook::BLEND_*`; the same arithmetic on the CPU for the test is `LatBlend::Shares_At`):
* The wide field is read first. Where every cell in reach is one plain ground the pixel keeps its art and nothing else is read.
* The bend: three octaves, `BLEND_SHIFT_BROAD` 0.36 cell at `BLEND_WAVES` 0.5 waves per cell, `BLEND_SHIFT_MID` 0.14 and `BLEND_SHIFT_FINE` 0.05, each at `BLEND_OCTAVE_STEP` 2.6 times the wave number of the one before. The amplitudes are those of the field's rare peaks; a typical shift is a quarter of that (about a tenth of a cell), and no outline was measured more than a third of a cell from the classic one.
* Toward a neighbour that is not open the bend is multiplied by a smooth step of the distance to it, reaching nothing at its edge and all of it a cell away (`LatBlend::Bend_Fade`). A tap that lands in a cell that is not open reads the pixel's own place instead. Beside a slope, cliff, shore or road the picture is therefore the classic pieces with the same feathered edge.
* Shares (`LatBlend::Weights`): a group within `BLEND_BAND` 0.5 of the highest takes part, linearly; where two are level the pixel's classic ground counts as the largest.
* Art: the pixel keeps its own art when its classic ground has the whole share and, in a piece, its own share of that ground is at least `BLEND_SOLID` 0.86. Otherwise the ground with the largest share is the art (its own tile if that is the pixel's classic ground, else that group's plain tile; class tables mixed by the shares) and up to two more are mixed in after the colour table.
* Tone: clear, sand and rough ground move at most `BLEND_DRIFT_CLEAR` 0.10, `BLEND_DRIFT_SAND` 0.12 and `BLEND_DRIFT_ROUGH` 0.15 of the way toward the mean colour of the earth grounds in the wide field, scaled by how far the wide coverage of the ground itself is below 0.95 (none inside a patch, all of it where the ground covers half or less of the cells round the pixel).
* With the option on, the plain tint (section 5) gains an octave with features a few cells wide, stretched and cut at `BLEND_TINT_MID` 0.04, so repeated tile art differs from place to place (measured on `2temp7.map`: 5th to 95th percentile -3.8 to +3.3 percent).
* Needs the cell light field (one colour table for every tile); without it the option draws the classic picture.
* `[Benchmark] LatTune=` (bench only) replaces the constants in the order band, waves, unused, three shifts, octave step, solid, tap distance, tint octave, a factor on the drifts.

Shape checks. The unit test `latblend` draws a map of painted shapes (a patch, a patch with a hole, a strip a quarter of a cell wide, an H-shaped tuft, islands of a few pixels, a second family, two plain families side by side, a closed block) through `Shares_At` and fails when a ground's area leaves 0.95 to 1.05, a patch is lost, split or new, a hole of under two cells appears or closes, an outline moves more than a third of a cell, or a patch is held together by a stretch under three pixels wide. On the game's own pictures `bench/results/latfix1226_f5/tools/shape5.py` does the same from debug views 8 and 9; its table is `shape_table_n1.txt`.

Debug views (`[Benchmark] LatDebug=`): 1 the field code (hue the class; dark not open, dim a piece), 2 the pixel's share of each group as a colour (dim where it keeps its own art), 3 ground class per pixel after the blend, 4 ground shading off, 5 relief off, 6 plain tint off, 7 ground variation off, 8 the classic ground of each pixel, 9 the ground with the largest share.

Still wrong (round f5): borders are the classic outlines moved by a few pixels and feathered, so the angular half-cell steps where sand lies directly on rough ground are waved and softened but still read as diagonal runs; beside a slope, cliff, shore or road the bend fades out and the classic piece outline shows, feathered; a tuft about a cell across can be turned enough to read as a different shape; the painted dark fringe of a grass piece is partly lost where the border moved; the repeating streaks of rough ground on `2temp7.map` are the map's own layout of cells (the same run of pieces placed again and again) and are unchanged; snow rock and grey ground are untouched.

Cost, measured (`mutants.map`, the owner at work): see `_triage/progress-latfix-1226.md`.

Two-state ground picture in repeated benchmark runs (found here): the grass band phase (`Ground_Step`) and the foliage flutter phase (`spritefx.cpp`) were sums over drawn frames that began at the first frame drawn, and the first world frame is drawn either before or after the voxel renderer reports ready, one tick apart. Both phases are now `GroundVar::PhaseClock`: speed x clock while the speed holds, carried over without a jump when the storm level changes it. The count of extra images differed for the same reason in the first version only (a stand-in tile's extra image on the early frame); no tile is stood in for now.

Round f6 (2026-11-28, commits c1960083 to 5aa7e1f2): the read is nine taps over 0.18 cell with fine noise on each partial share (a noisy drift, corners shared by three or four grounds), a further bend along straight runs of one transition piece, the painted fringe laid along the border, a slow rough tint, closed cells whose art is no family standing in for clear ground, and tufts under about a cell drawn as painted. The text above describes round 5 where it differs; `latblend.h` and `docs/_triage/progress-latfix-1226.md` (round 6) are current. Shots: `bench/results/latfix1226_f6`.

Owner round 1 (2026-11-28, commit 86bc2220; head 651c4125): the bent classic picture and its taps are gone. `LatBlend::CoverMap` now builds a fine field, two texels a cell, in the same image as the two wide squares (`_LatWideTex`, 1024 x 1536): each family's painted coverage (per quarter of a piece, `Piece_Subs`) smoothed with a bell of 0.42 cell over the cells that can be read (a closed cell whose art is no family counts double as clear ground, one that cannot be read not at all), then levelled cell by cell so that the ground above a half share has the painted area (`Level_Cell`: a thin strip and a hole survive). A stair of whole cells becomes one line through the middle of its steps, and two families side by side cross-fade into each other with no clear ground between. The shader reads the field once at a position bent by two octaves (0.30 and 0.12 cell peaks at 0.45 and 1.0 waves a cell; nothing fades the bend near closed cells now), mixes grass, crystal and mold ground with the pixel's own painted share (`Detail_Mix`: 0.45, rising to all of it where the two differ by 0.35 to 0.65, read in place and not bent), pushes each partial share with blotch noise read at the pixel position (13 and 6 pixels a wave, round on the screen), and cross-fades over a band of 0.16. Grass, crystal and mold patches under two cells of joined ground are drawn as painted, fading to the full redraw at four; sand and rough ground are always redrawn. The fringe tone comes and goes with its own noise (11 pixels a wave), and the rough tint grows from nothing at a patch's border. Reads at a border: up to 13 (round 6: up to 31). `LatTune` order: `docs/GPU_BENCH.md` in the engine tree. Where the text above differs, `latblend.h` and `docs/_triage/progress-latfix-1226.md` (owner round 1) are current. Shots: `bench/results/latfix1226_owner1` (INDEX.md).

Owner round 2 (2026-11-28, commit f39d1983, on a merge of 26.11.22): two rules. (1) A cell that is not open and whose art looks like a family (`Lat_Stand_In`, a bit a family in `CoverMap::Looks`) counts in `Blur_Cell` as ground without it, at the stand-in weight, for every other family that keeps no share of its painted outline (sand and rough ground); for the family it looks like it still takes no part. A row of slopes that read partly as dirt and partly as rough earth therefore pushes sand back alike (tactical 148:132). (2) Painted families (`CoverMap::Set_Painted`; the snow theatre's rock and grey ground, groups 2 and 4, `u_latBlend[5].w`): their cells are open and keep their art, they are drawn nowhere else, and their coverage counts as the other family's where that family's coverage is 0.04 to 0.30 or more (`PAINTED_ZONE_*`), so rough snow runs up to the painted rock; inside a painted cell the other family takes only the part of a pixel whose painted share is under 0.20 to 0.65 (`PAINTED_OWN_*`). A painted cell's pixel that is wholly its own ground is drawn as a cell that is not blended. Grey transition tiles are road land and stay closed. Shots: `bench/results/latfix1226_owner2` (INDEX.md).

## Files

`code/gputerrain.cpp`, `code/gputerrain.h` (`GpuGroundLook`, class ids, class table), `code/shaders/fs_gputerrain.sc` (sampler 10 and `u_latBlend`; new sampler 5, uniforms, ground block, `Ground_Tap`; samplers 8 and 9, `Cell_Light`), `code/shaders/vs_gputerrain.sc` (the cell in `v_texcoord3.zw`), generated shader headers, this document, `docs/dx12_gpu_plan.md` section 12.

## 12. Relief at class borders (ground-1203; the blend-band factor was removed with the cross-fade in latfix-1226)

Owner report: bright ridge and dark groove along every border between rough ground and the sand or clear ground around it, in a build with blended ground. The relief of section 2 reads the art's luminance as height; the slope is divided by the local mean, so a step between a dark patch and light ground has a relative slope of 0.3 to 0.6 and saturates the clamp (`RELIEF_MAX`, 10%) on both sides, a bright ridge on the lit side and a dark groove on the other. The same slope drives the grass tuft depth and blade sheen and the relief half of the G-buffer normal, which the light pass lights with the sun and the lamps. The cause was found by reading, not by a capture.

Fix (`fs_gputerrain.sc`, no new uniform): the relief weight `rfade` is multiplied by two factors before it reaches the shade, the tuft depth, the sheen and the normal. `rel_step` is `1 - smoothstep(0.22, 0.5, |grad| / mean)`, so steps fade out and grain (0.05 to 0.2) is untouched. `rel_mix` applies on blend pixels only: with `own_w` the blend weight that falls on cells of the pixel's own group, it is `1 - smoothstep(0.03, 0.4, min(own_w, 1 - own_w))`, so relief is off at the middle of the band and back to full where one group owns the pixel. Ice crack lines keep the unmodified fade. Applies to every blended class (clear, sand, rough, green, crystal, mold, snow rock).

## 13. Ground variation (terrain-1207; built, not run)

Request: remove any semblance of tile repetition. Default on (`[Video] GroundVariation=`, row "Ground variation"), GPU world view true-colour frames only. Render-only: every term is hashed from the map seed (`GroundVar::Map_Seed`, scenario name and map size) and the cell position, never time or the simulation's random numbers, so it is stable under scroll and zoom (the shader reads the interpolated cell position `v_texcoord3.xy`, not screen pixels). All terms multiply the lit colour, so shroud and fog darkness stay; the map edge clip runs later. The Developer page's "Ground variation" scale multiplies every term. Constants: `GpuGroundLook::VAR_*` and the class table `GpuGroundLook::VAR` in `gputerrain.h`; helpers and their test in `groundvar.h` and `tests/groundvar`.

Before this work the ground varied by the tint of section 5 (plain classes, about 20 cells and 70 cells, brightness and warm/cool only, drifting with the game clock), relief, grass, the Firestorm look, ice, LAT blending, cell light blending and soil dampness near water. The visible repeat came from the engine's own variant choice, `CellClass::Clear_Icon`: a scramble table of 4x4 or 8x8 cells.

1. Macro variation: two octaves of value noise at 1/36 and 1/210 per cell (far octave share 0.55) drive brightness, saturation and hue (a rotation about the grey axis) with their own noise channel each. Strength per class (`VAR`: brightness 2.5 to 6 percent, saturation 3 to 12 percent, hue up to 0.05 rad); the snow theatre uses 0.35 of it. The map seed shifts the noise window by up to 400 cells. The older tint stays as it was.
2. Detail layer. No per-class detail texture existed (relief reads the tile art itself), so a 128 px tileable RGBA8 texture is made once at start (`GroundVar::Make_Detail`): fine grain, blotches, gravel and fibres, each scaled to the same Gaussian-like spread (sigma 40 levels). `Ground_Detail` reads it three times on a triangle grid at hashed offsets and blends with weights divided by the root of their squared sum (Heitz and Neyret), which keeps the spread, so no inverse histogram table is needed and the layer has no repeat period. Per class channel weights and a strength of 4.5 to 5.5 percent per two sigma. It repeats every 4 cells in texture space (`VAR_DETAIL_CELLS`); the blend hides that.
3. Variant mixing: in the tile walk (`gputerrain.cpp`, `Gvar_Varies`) a flat plain tile (clear, grass, rough, sand, plain classes; sub-tile 0, no ramp, no extra image) whose set has several variants draws the variant `GroundVar::Plain_Variant` picks. Cells split by the parity of x + y: one parity draws a free hashed variant, the other a hashed variant that none of its four orthogonal neighbours draws, so equal orthogonal neighbours never occur (for two variants that is a checkerboard, the only way; below six variants the free parity leaves the last variant out so the other parity always has one). Cells outside the plain classes, apron cells, slopes, cliffs, shores, roads and LAT pieces keep the engine's pick. Map data is not written.
4. Micro scatter: the ground is cut into `VAR_SCATTER_CELLS` (2) sub-cells per cell; 5 to 9 percent of them (by class) hold one decal whose shape stays inside the sub-cell: pebbles (clear, plain, rock), tufts (grass), cracks (rough), drift lines (sand, and snow in place of pebbles). Procedural shapes in ground axes, so they are foreshortened with the ground; the decal's strength is faded by the ground field's plain share (roads, pavement, cliffs, other ground), by Tiberium proximity and by the ambient darkening field (structures and cliff feet).
5. Context tint: plain ground beside any non-plain, non-water cell (roads, pavement) is greyer and 7 percent darker (the half cell where the plain share falls from 1 to 0.5, broken up by noise; near water the existing dampness handles it). At a cliff's foot (a cell two or more levels higher among the four cells nearest the pixel, from `s_cellHeight`) the ground is up to 7 percent darker and 8 percent more saturated. Dampness near water was already present (section 5).

Limits: nothing was run or seen; all strengths are first guesses. The macro terms step by class strength at a class border where classes differ (Firestorm ground uses about half). Decals are procedural and simple. Variant mixing relies on sets having more than one variant; a set with two variants becomes a checkerboard. Cost, not measured: a few more noise reads and 3 detail fetches per ground pixel, plus 5 height fetches on plain ground when the cell light field is on.

## 14. Ground shading carried across cliffs, rock slopes and extra images (tiles-1281, 2026-12-04; run in game)

Found by dividing a picture by the same view with ground shading off (`LatDebug=4`): every tile of no ground class (cliff pieces, rock slopes and rubble, shore pieces) and every extra image was a flat island of unshaded art with a hard cell-edge border, against ground shaded by -6.5 to +16 percent. Four terms stopped at those borders: the macro variation (per class, no fade), the plain tint and soil bleeding (faded to nothing over the half cell before the border), the wear tint (meant for roads, full at the border of any cell that is not plain, so a dark band ran along every cliff) and the cliff foot darkening (plain cells only).

What changed (`gputerrain.cpp`, `fs_gputerrain.sc`; no new sampler, the terrain shader uses all sixteen):
* Natural ground of no class: a tile of no class whose land type is rock or beach (snow theatre: also snow on ice land), and that the walk does not draw as water, shore or crystal cliff, is drawn as kind 2 (`KIND_FIRST`, class 0, until now unused). The shader's class row 0 has a plain share of 1 and nothing else, so such a tile takes the plain tint, the soil bleeding near water and Tiberium, the cliff foot darkening and the macro drift, and no relief, detail, scatter or grass. `Ground_Natural`, `Ground_Cell_Tone`.
* The ground field's plain share (G) is 1 on those cells too, so the plain effects of the ground beside them no longer fade toward a cliff, and the wear tint is left to roads, pavement and water edges.
* The macro variation is a field, not shader noise: `s_tibField` is now two squares side by side (1024 x 512). The second holds per cell the drift itself: the map's slow noise at the cell (`GroundVar::Macro_Drift`, two octaves of integer-hash value noise at 1/36 and 1/210 a cell, seeded by the map seed, each channel -1.6 to 1.6) times the brightness, saturation and hue swing of the cell's class (`GpuGroundLook::VAR`; natural ground of no class, shores and crystal cliffs take the clear class's), as a byte: 128 none, 1 and 255 -/+ `VAR_FIELD_RANGE` 0.2. Every tile that is not water reads it between cell centres and applies it, whatever its kind: classed ground, cliffs, shores (not their water pixels), roads, pavement, extra images. Toward a road or pavement cell (none) it fades across the cells on both sides. The shader no longer evaluates the six noise reads a ground pixel that the drift cost. The drift's pattern on a map is therefore not the earlier releases' (another noise); its strength per class is the same. Rows are written and uploaded only when a cell's class in them changes or on a new map (`Var_Update_Field`, a second row hash over the class bits); the first square's upload is unchanged.
* Extra images: an image over a diamond of plain or natural ground is drawn as kind 2 and takes the tint and drift. Its map position is not the instance's (which means nothing for an extra image): the pixel is placed on the plane of its tile's diamond, from the pixel, the map corner's absolute pixel and the tile's lift (`u_gvar[5].yzw`; `GroundVar::Plane_Place`), and then moved straight toward the viewer onto its own cell (`GroundVar::Light_Place`): the point of its diamond below the pixel on the screen. The ground field, the drift and the cell light are read there, so they run on from the diamond onto the image and from one cell's image to the next along a cliff.
* Cell light on extra images (section 9): an extra image took its own cell's light. It now takes the blended light at that point of its diamond, with the same height rule as a diamond. A cliff face is therefore lit at the level of the ground at its foot, as before, and its light has no step from cell to cell along the cliff under a lamp or with height shading.

Still per class, by design: relief strength, the detail layer and scatter decals (texture, zero mean). Sprites (units, buildings, overlays) still take their own cell's light. Limit: where a cliff bends, two faces side by side read the ground field a cell or two apart, so the Tiberium bleed can differ by a step of about 2 percent on the rock there.

Measured on `mutants.map` and `access.map` at 3840 x 2160: see `_triage/progress-tiles-1281.md` (pictures in `_triage/shots-fixes-1280/tiles-1281`).

## 15. Ground blended over stock slopes (latedge-1503, 2026-12-05; run in game)

Owner, 2026-12-05 (`_triage/shots-owner-1205/24_lat_grass_hard_edges.png`): "these hard edges are not acceptable".
Until now a stock slope was not open ground: the shader left it as its picture, and lat-1306 laid a ground on that
picture on the CPU per cell and neighbour case. Every such border followed the cell (mask triangles, straight
diagonals), and the field of the flat ground never reached into the slope.

What it does now (`gputerrain.cpp` `Lat_Blend_Slope`, `Lat_Slope_Light`, `Lat_Set_Slope_Cell`, `Lat_Slope_Row`;
`latblend.h` `Pack_Slope`, `SLOPE_NEAR_*`, `BROAD_KERNEL`; `latgensets.cpp` `LatGen_Slope_Light`; `fs_gputerrain.sc`
`Lat_Ramp_Place`, `Lat_Slope_Texel`, `Lat_Slope_Lift`):
* A stock slope of open land (ramp set and ramp edge fix-ups, both theatres) carries field code 32 (`CODE_SLOPE`, with
  open and group clear) and the atlas place of its light box. Its diamond and its raised art (the extra image, whose
  flags now carry the ramp type) are both blended. The pixel's map place is found on the ramp from its corner heights
  (12 rows a level, bisection along the column), so the field, the bend and the noise read on the slope join those of
  the flat cells round it without a step. The slope's own art is clear ground; a family's plain tile drawn there is
  read at flat ground's density (latedge-1503 follow-up): where the pixel would be on flat ground at the level of the
  slope there (0 to 2 levels above the cell's own, the ramp's height moved by noise of about 6 px, `LatGen::Slope_Lift`),
  so one texel is one pixel as on flat ground and the flat cells at that level show the same texel at the same pixel
  (`LatGen::Slope_Texel`); the lower ground's tiling gives way to the upper one's along a ragged line across the
  slope's middle. (Read at the flat texel of the ramp place, as at first, one texel covered several pixels of a steep
  face: stretched, vertically streaked grass.) The tile is multiplied by the light box: per pixel of the slope's art box the art's mean
  brightness within 3 px over flat clear ground's (0.45 to 1.6), made once per slope record and uploaded into the tile
  atlas (red channel). On a slope the detail mix and the small-patch keep are off (it has no painted picture), and
  where every cell round it is one ground the slope is that ground.
* Field: a slope that `Slope_Ground` lays (≤ 2 other edges) stands in for that ground; every other stock slope cannot be
  read. Texels of cells that cannot be read take, besides the narrow bell, a broad one (`BROAD_KERNEL`, 2 cells each way)
  of readable ground, more of it the less of the narrow bell they find (none from half its weight up, which every open
  cell's texel has), and fade toward none below `BLUR_TOTAL_MIN`, so ground carries on over a slope band a few cells wide
  and never ends in a step along the texels. The rows rebuilt round a change grow to `FIELD_REACH` 7.
* Beside a slope: per cell the scan records which of its 8 neighbours are stock slopes (low byte of the field texel's
  third channel). Toward them the flat cell's detail mix and small-patch keep fade to none over half a cell, so a piece
  painted up to a slope's edge meets the slope's field-drawn ground without a straight cut.
* `Slope_Ground` answers are asked again by the rolling ground scan on one pass in 8 (they change only with the tiles).
* Debug view 10 (`[Benchmark] LatDebug=10`): a slow wave of the map place the blend reads (blue on a slope).

Limits: the slope's light is its art's, so a ramp's fold between two faces (a corner ramp's centre column) stays a
crease in the ground drawn on it, as in the stock art. The snow theatre's painted families (rock and grey ground) keep
their art, so their staircase outlines along the cell layout are unchanged. Frame time: `_triage/progress-latedge-1503.md`.

## 16. Grass clumps, blades and trails (grass-2901, 2026-12-12; run in game, look not judged by the owner)

Reference: Ghislain Girardot, "How I built a realistic grass shader in UE5" (YouTube `yYE1Hfg067I`); the owner chose
both parts below, blades that hide feet, and trails. The video shapes 3D grass cards in the vertex shader. Here the
ground is 2D tile art at one art pixel per screen pixel (a cell is 48 x 24 px at 4K), so its ideas are taken over as
follows: clumps, a wind phase per clump, a faked normal and colour per clump go into the terrain shader; its bend, wind
and landscape mask drive a new layer of short blades; card rotation, camera facing and opacity tricks are not needed
with a fixed isometric camera. Same gating as section 3 (grass classes only, true colour, Modern HD, no compare frame,
no snow theatre). Render-only.

Shared code: `code/shaders/grass_common.sh` (`Grass_Clump`, `Grass_Band`, `Grass_Lean`, `Grass_Dry`). A clump is a
jittered Voronoi cell on the ground point (absolute screen pixel with y doubled, as every ground effect here), about
`CLUMP_SIZE` 13 ground px across. Terrain pass and blade layer read the same clump at the same point.

**Clumps in the terrain shader** (`fs_gputerrain.sc` block "2. Grass", after the sheen; `GpuGroundLook::CLUMP_*`,
`u_grass[4..6]`, `Grass_Fill_Params`). Per grass pixel: the clump's lean is outward from its centre (`CLUMP_OUTWARD`
0.9), a slant of its own (`CLUMP_OWN` 0.6) and the wind's push (`CLUMP_WIND` 0.45 x (0.45 + 0.55 x band) x (1 + 0.8 x
storm)); the band is section 3's, its phase spread per clump by `CLUMP_PHASE` 1.4 rad so neighbours move out of step.
The pixel is lit by its offset in the clump (a dome) and by the clump's lean, both dotted with the relief light
`u_ground[2].zw` (the sun's ground direction with Sun shading on), up to +/-`CLUMP_LIGHT` 12 %, halved at full night;
the gaps between clumps (F2 - F1 below 0.22) are up to `CLUMP_GAP` 10 % darker. `CLUMP_DRY_SHARE` 18 % of the clumps
are drier, plus `CLUMP_WILT` 0.8 x the ground field's Tiberium proximity: up to `CLUMP_DRY` 16 % toward yellow-olive
(red +0.55 x, green +0.12 x, blue -1 x). A low sun (`u_waterSky[2].z`, none at night) gives the rim of clumps leaning
away from it a warm lift of up to `CLUMP_BACKLIT` 10 %. Everything multiplies the lit colour and is weighted by
`grass_w`, so it fades toward non-grass cells as the rest of section 3. Cost: one 3 x 3 Voronoi search (9 hashes) per
grass pixel.

**Blade layer** (`code/gpugrass.cpp/.h` `GpuGrassLook`, `code/shaders/vs_grassblade.sc`, `fs_grassblade.sc`,
`varying_grassblade.def.sc`). `GpuTerrain_End_Recording` hands the frame's terrain instances to `GpuGrass_Prepare`,
which keeps the grass diamonds (kinds `KIND_FIRST` + `GROUND_GREEN` / `GROUND_LAT_GREEN`, depth tested, no extra image,
no ramp, cell on the playable map). `GpuTerrain_Submit_Shadow` then calls `GpuGrass_Submit`: one instanced draw into the
object view before any sprite (the view is sequential), one instance per grass diamond (its terrain instance as it
is), `BLADES_PER_CELL` 40 quads per instance.
* Vertex shader: each slot hashes a place in the cell to a pixel of the diamond (the root), reads the tile atlas there
  (palette index 0: no blade; on a blend tile the root's colour must pass the green test, `GREEN_LO`), and stands with
  probability `DENSITY` 0.70 x the ground field's grass share x the blade mask. Height `HEIGHT_MIN` 3 to `HEIGHT_MAX`
  6.5 px, times 0.75 to 1.25 by clump, times 0.6 to 1 by grass share. Lean: the clump's (same terms as the terrain,
  with the band and gust evaluated at the root exactly as the terrain's sway does), plus +/-`OWN_SCATTER`/2 per blade,
  plus a flutter of `FLUTTER` 0.22 at `FLUTTER_SPEED` 0.55 rad per frame in gusts (none with Reduce flashes). The tip
  moves `LEAN_PX` 0.85 x height x lean along the lean on the ground (screen y halved) and drops as the blade bends.
  The quad is the blade's box plus a pixel.
* Fragment shader: one pixel a row from root to tip, x curving toward the tip as s^(1 + 0.8 x lean), widened where a
  row is crossed steeply so the line has no gaps. Colour: the blade scales the picture already under it by a factor
  (`ROOT_TONE` 0.68 at the root to `TIP_TONE` 1.45 at the tip, +/-`LIT_SIDE` 25 % by lean toward the light, dry
  clumps' tips toward yellow-olive by `DRY_TIP`, `NIGHT_CALM` 55 % of the contrast gone at full night), blended as
  dst x (rgb + a) so factors up to 2 fit the 8-bit world target. It never paints a colour of its own, so the light
  level, cell light, sun shadow, fog and night under it stay; the shroud, weather grade and lights are later passes.
* Depth: every pixel of a blade takes the ground's depth at its root (tile base depth + the root's Z byte) less half a
  unit, so it is in front of the ground behind it, and sprites nearer than the root (lower on screen) are drawn over
  it while units standing behind a root have their lower pixels covered. The G-buffer is not written: under a blade
  the light pass sees a depth that does not match the ground's key, as for any sprite.
* Blade mask (red channel of the field below): 0 on a grass cell with an overlay (Tiberium, veins, walls), a smudge,
  a structure or a terrain object, refreshed for the grass cells in view each frame; read bilinearly with
  smoothstep(0.5, 1), so blades fade out over half a cell toward those cells instead of stopping on the diamond.

**Trails**: a render-side RG8 field of 1024 x 1024 texels (`FIELD_PER_CELL` 2 a cell; R the mask, G how flat). Each
prepared frame every unit and soldier that is on the map, active, on the ground, not underground, not on a bridge,
uncloaked and seen normally, and not under shroud or fog, stamps a disc (`TRAMPLE_RADIUS_VEHICLE` 0.45 cell,
`TRAMPLE_RADIUS_INFANTRY` 0.22) with the game clock (`RenderInterp::Game_Seconds`, still while paused). A texel stays
flat for `TRAMPLE_HOLD` 4 s and recovers by `TRAMPLE_RECOVER` 30 s; only the box of texels that changed is uploaded.
A clock going back (new game, load) clears the field. Flat blades are a third of their height, lie along their lean
and are paler (the undersides). The terrain shader has no sampler left (all 16 are bound), so the clump shading does not
see trails; the blades carry them.

Checks (bench, `mutants.map` view 157:92 and 177:127, 3840 x 2160, `work/_scratch/grass-2901`): simulation checksums
equal to the unchanged build at frame 600 in the calm and drive runs; a debug colour run showed the blades rooted on
grass only, passing the depth test with their real depth, and the trail of a squad across the grass patch at 177:127.
At 1x the blades read as a finer vertical grain and lighter tips in the grass rather than as separate blades; the
constants are first guesses for the owner to tune on screen.

Switch (wave 3000): `[Video] GrassBlades=` (`OptionsClass::GrassBlades`, default yes), the "Grass blades" row in Video,
World and effects. Off: `Grass_Fill_Params` sends clump size 0 (the shader's own "clumps off" value) and
`GpuGrass_Prepare` gets on = false, so no clumps, blades or trails; the rest of section 3 stays.

Checks of 2026-12-13 (wave 3000, after the merge of 26.12.14, `work/_scratch/grass-2901/results3000`): `mutants.map` at
3840 x 2160, noon and 01:00, and `springs.map` (snow): blades on 3731 to 4060 grass diamonds by day and night, none on
snow and none with the row off; FCRC lines of the on and off runs equal on all 620 frames. Frame cost, two warm on/off
pairs alternated: 93.1 against 98.2 average fps, about +0.5 ms a frame (GPU median 5.98 against 5.42 ms; three bench samples a run, so noisy).

Limits: blades only on flat diamonds (none on grass slopes or laid slope ground); a blade's tip can cross onto the
neighbouring tile and over a dirt pixel; where two blades overlap the nearer one scales an already scaled pixel; a
blade over a unit's lower body shows the ground colour behind it (the unit is rejected by depth there), which is the
intended feet-in-grass look but also covers the bottom pixels of a unit's selection marker or shadow there. The light
pass treats blade pixels as non-ground (no relief normal).
