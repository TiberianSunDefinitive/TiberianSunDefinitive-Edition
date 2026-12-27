# GPU world view: stealth and water shaders (2026-11-15; built, never run)

Both effects exist only on frames the GPU draws the world (GpuSprite_Skip_Cpu: world view on, not a compare frame), in Modern HD. View off, compare frames and Classic mode are unchanged. Render-only: no simulation state, no simulation random numbers, no read-back. Nobody has seen either effect on screen; every value below is a first guess to tune.

## 1. Lifetime

Everything both shaders need is captured when the frame is recorded (end of GScreenClass::Render), never read from game data at present time:
- Stealth: the cloak parameters are stored on the sprite record when it is tagged; the bake turns tagged records into silhouette quads with their atlas places (gpusprite.cpp Bake_Records -> GpuPost_Fx_Scene_Cloak).
- Water: the per-cell water codes are written into the terrain instances when the frame is prepared; the clock is taken then too (GpuTerrainView::WaterClock, GpuLightView::WaterClock).

## 2. Stealth: silhouette refraction

**Who gets it.** cloak.cpp StealthEngineClass::Render_Optical_Camouflage, after all its existing tests (Modern HD; an unrevealed enemy returns before anything; bounds), tags the sprite record just made for the object (GpuSprite_Tag_Cloak: the last record, must overlap the object's rectangle, not interface, not already tagged). Callers: voxel units (TechnoClass::Draw_Voxel and Techno_Blit_Voxel, as before) and, new, shape-drawn objects in Techno_Draw_Object for the INDISTINCT / DARKEN / RIPPLE / SHADOWY visuals (Gpu_Cloak_Tag_Shape, techno.cpp), through the same Draw_Optical_Camouflage_If_Visible tests. If no record can be tagged the old elliptical GPU field (kind 2) is used as before.

**Visibility rules (unchanged).** An enemy cloaked object the CPU does not draw for this player (Visual_Character HIDDEN) is never drawn, so it is never tagged and never refracts. Shroud and fog tests are those of Draw_Optical_Camouflage_If_Visible. The effect adds nothing to the light pass, shadows, the occluder map or bloom: it is a scene-pass read of the already drawn picture (vehicle lights and the occluder map already skip anything cloaked). Health bars, selection, pips and text are in the interface layer, drawn after the scene pass, so they are never bent.

**Model (fs_worldfx_scene.sc kind 3).** Drawn in the scene pass (VIEW_WORLD_SHOW, after the world target is shown, before the light pass and the grade), reading the copy of the world taken after the sprites. Per pixel of the object's image plus a 3-pixel halo:
- silhouette field = (2 c0 + four neighbours at 2 px) / 6 from the 8-bit sprite atlas (index 0 = empty); 0 outside: the pixel is left untouched;
- inward gradient of the neighbours = the edge normal;
- displacement = (ripple x RIPPLE_PX + gradient x BEND_PX) x strength x field, ripple = two crossed sine products in view pixels moving with the phase;
- one-pixel colour fringe across the edge (red and blue read 2 px either side along the normal);
- edge highlight: pale cyan (0.55, 0.85, 1.0) x HIGHLIGHT x min(strength x HIGHLIGHT_PER_STRENGTH, 1) x edge level x edge mask x a slow pulse;
- (de)cloak sweep: a band SWEEP_BAND_PX high moving down the image with the stage progress, cyan to violet, SWEEP_GLOW;
- result = mix(picture, bent, clamp(strength x BLEND_PER_STRENGTH, 0, BLEND_MAX) x field) + glow.
Transitions come from cloak.cpp's own per-stage curves (strength, alpha, sweep progress), so cloaking and decloaking ramp in and out over the cloak stages.

**Inputs from cloak.cpp.** strength = DistortionStrength (0.035 .. 0.10); edge = clamp(Alpha + 2 x ChromaticAberration, 0, 1), sent as 16 levels; sweep = EnergySweepProgress; phase = ShimmerWavePhase - 0.085 x (1 - RenderInterp::Alpha()) (advances with game frames, smooth between ticks, still when paused).

**Values (gpupost.h GpuCloakLook, the only place they are set).**

| Value | Chosen | Meaning |
|---|---|---|
| RIPPLE_PX | 60 | ripple shift, pixels per unit strength (0.05: 3 px) |
| BEND_PX | 70 | edge bend, pixels per unit strength (0.05: 3.5 px) |
| RIPPLE_FREQ | 0.21 | ripple wave number, radians per pixel |
| RIPPLE_SPEED | 2.4 | ripple radians per unit of phase |
| HIGHLIGHT | 0.20 | edge highlight added at full edge |
| HIGHLIGHT_PER_STRENGTH | 9 | edge factor per unit strength, capped at 1 |
| BLEND_PER_STRENGTH | 11 | share of the bent picture per unit strength |
| BLEND_MAX | 0.9 | most of the bent picture shown |
| SWEEP_BAND_PX | 14 | sweep band half height |
| SWEEP_GLOW | 0.30 | sweep band brightness |
| GPU_CLOAK_HALO | 3 | pixels round the image the bend may reach |

**Cost (estimate).** One quad per visible cloaked object image, about 9 texture reads per covered pixel; a stealth tank is about 60 x 50 px, so well under 0.05 ms for a handful. Nothing when no cloaked object is in view (no quads, the scene copy is skipped).

**Known limits.** The silhouette is the object's whole image, not its visible part: something drawn in front of a cloaked unit inside its image rectangle is bent too. TC32 frames of a tagged object are drawn from their 8-bit frame (the silhouette is read from the 8-bit atlas). Structures: see 2.1 (since 2026-11-15 they have their own whole-building silhouette). The cloak generator field itself has no effect here. The tag takes the last record made; if an object's own record was not made (off view) and the previous record overlaps its rectangle, that record would be tagged instead (only ever an object already visible).

## 2.1 Stealth on buildings (2026-11-15; written by an interrupted session, reviewed and finished the same day; built, never run)

**Why a group.** A structure is drawn with several images (body, bib, damaged/active frames, door, turret voxel, its building animations in other layers, the factory door), each its own sprite record. Tagging each image separately would bend each one on its own, with seams and doubled edges where they overlap. So every image a cloaked or fading structure is drawn with this frame joins one silhouette.

**Who gets it.** cloak.cpp `StealthEngineClass::Gpu_Building_Group_Begin` opens the group (gpusprite.h `GpuSprite_Begin_Cloak_Group`) only when: the GPU draws the world (`GpuSprite_Skip_Cpu`), Modern HD, the scene list is recording, the object is a building, and it is cloaked or fading (`Cloak != UNCLOAKED` or `TranslucencyLevel > 0`). It is called from `BuildingClass::Render` (body and extras) and `AnimClass::Draw_It` (a building's own animations), both of which first return for a building whose `Visual_Character()` is `VISUAL_HIDDEN`; the group opener repeats that test defensively. A unit leaving a factory is drawn outside the group (`GpuSprite_Suspend_Cloak_Group` in `BuildingClass::Draw_It`). Per-image stealth tags for buildings are refused on GPU frames (`Draw_Optical_Camouflage_If_Visible`, techno.cpp), so a turret is never bent twice.

**Visibility (the absolute rule).** `BuildingClass::Visual_Character` (building.cpp): a structure with `Cloak == CLOAKED` or `TranslucencyLevel > 10` is `VISUAL_HIDDEN` unless the local player may see the cloak (`TechnoClass::Is_Cloak_Visible_To_Local_Player`: owner, a house under the player's control, an ally, ObiWan, Debug_Map). Sensors do not change the drawn result (they change only the raw, targeting form). Such a structure is never drawn on either path, so it opens no group and gets no draw, no hint and no side effect: its lights and lamps are skipped by the structure light loop and the tower loop (tactical.cpp, `gpu_lighting.md` section 17), it is left out of the occluder map, its animations are not drawn (`AnimClass::Draw_It`, `Set_Anim_Translucency` 16), weathering is never applied to a grouped record (`Emit_Weathering`), and it casts no light shadow (no record). An enemy structure in the first part of its fade (`TranslucencyLevel` 1..10) is drawn by the CPU path for everyone (INDISTINCT, then DARKEN) and so is drawn here, with the stealth look, until it reaches 11; from then on, nothing.

**Readable own and allied structures.** Own and allied structures stay drawn at every level (the CPU's SHADOWY, 50% translucent, above 10) and selectable (selection uses the same `Visual_Character`). The refraction on a building is weaker than on units: strength `BUILDING_STRENGTH` 0.035 at a full cloak (ripple about 2 px, edge bend about 2.5 px) and at most `BUILDING_BLEND_MAX` 0.55 of the bent picture, so the structure under it stays legible.

**Transitions.** The look follows the building's own fade, `TranslucencyLevel` 0..15, which moves one step a game frame while cloaking or uncloaking (about a second each way at normal speed; a stealth generator losing power drops the field the same way). Between game frames the level is carried by the render interpolation (`level -= 1 - alpha` while cloaking, `+=` while uncloaking), then smoothstepped: strength and edge = their full values x smoothstep(level / 15). The (de)cloak sweep band runs down the building's drawn parts while it cloaks and up while it uncloaks (`sweep = level / 15` while fading, none when steady). The phase is the shimmer phase (game frames, still when paused).

**Model (fs_worldfx_scene.sc kind 4, gpupost.cpp `GpuPost_Fx_Scene_Cloak_Group`).** At the bake (gpusprite.cpp `Add_Cloak_Member`) each drawn record of the group gives its image position, its place in the 8-bit atlas (a TC32-drawn image places its 8-bit frame for this) and its drawn rectangle; darkened records (the building's own sun shadow) and interface records are left out. One quad over the union of the members plus the 3-pixel halo, one submit per building. Per pixel: coverage = any member whose atlas pixel there is not 0; the same five-tap field, gradient, ripple, edge bend, one-pixel fringe, edge highlight and sweep as kind 3 (shared `Refract` function), with the building's own top row and height for the sweep and `BUILDING_BLEND_MAX` as the cap. A pixel whose world alpha is a unit's coverage mark (above 0.5: a unit lit per object, drawn in front of the building) is left as it is.

**Lights (added in review).** A structure the player is still shown while it cloaks gives less light as it fades: the structure light loop (tactical.cpp) multiplies its glow and its lamps by 1 - `TranslucencyLevel` / 15 on GPU frames, none at a full cloak, so a stealthed base does not glow. View off: unchanged.

**Review findings (2026-11-15).** Read end to end: cloak.cpp/.h, gpusprite.cpp (group open/close/suspend, record membership, `Add_Cloak_Member`, bake hand-over, weathering exclusion), gpupost.cpp (group submit, uniforms, copy box), fs_worldfx_scene.sc kind 4, building.cpp, anim.cpp, techno.cpp. The hidden-object rule holds on every path found (above). Token arithmetic (`previous + 2`, 0 = nothing) restores nested and failed opens correctly. Changed: the structure lights now fade with the cloak (above); this section was written. Not changed, listed as limits below.

**Values (gpupost.h GpuCloakLook).**

| Value | Chosen | Meaning |
|---|---|---|
| BUILDING_STRENGTH | 0.035 | strength at a full cloak (units use cloak.cpp's 0.035 .. 0.10) |
| BUILDING_EDGE | 0.55 | edge highlight level at a full cloak (0..1) |
| BUILDING_BLEND_MAX | 0.55 | most of the bent picture shown on a building |
| GPU_CLOAK_GROUP_MEMBERS | 16 | images joined into one building silhouette |

Kind 3's ripple, bend, highlight, sweep and halo values apply unchanged.

**Cost (estimate).** One quad per cloaked or fading structure in view; per covered pixel up to 5 x 16 member tests (most fail on the rectangle test) and about 9 texture reads. A large structure of 150 x 120 px: well under 0.05 ms. Nothing when no such structure is in view (no group, no submit, the scene copy is skipped).

**Limits.** More than 16 images: the rest are not bent (a few large structures with many animations could reach it). The "unit in front" test needs the light pass's per-object alpha mark; without the light pass a unit standing in front of a cloaked structure is bent with it. Another structure drawn in front, inside the cloaked one's silhouette, is bent too. A stealthed own structure still casts light shadows and still blocks light in the occluder map. TC32 emissive parts of a fading own structure can still bloom.

## 2.2 What reveals a cloaked or underground enemy (2026-11-15)

Every rule found by which the game decides that this player sees, or knows of, a cloaked or underground enemy object, and what the GPU view does with it:

| Rule | Where | Effect for the local player | GPU view |
|---|---|---|---|
| Drawn or not | `TechnoClass::Visual_Character` (techno.cpp), `FootClass::Visual_Character` (foot.cpp), `BuildingClass::Visual_Character` (building.cpp), not raw | A CLOAKED enemy unit is `VISUAL_HIDDEN` unless `Is_Cloak_Visible_To_Local_Player` (owner, player control, ally, ObiWan, Debug_Map). Sensors do not enter this form. While cloaking or uncloaking an enemy is drawn by stage (INDISTINCT, DARKEN, SHADOWY, RIPPLE, then HIDDEN at the last stage). Structures: hidden at `TranslucencyLevel` > 10 or CLOAKED. | Same test everywhere (`Tactical::Draw_Objects`, `BuildingClass::Render`, `AnimClass::Draw_It`); nothing drawn, tagged, lit, shadowed or weathered for a hidden object. |
| Sensor arrays | `BuildingClass::Enable_Sensor_Array` / `Disable_Sensor_Array` (building.cpp) set `CellClass::Is_Sensed(house)` (`SensedBy` bits) in a radius (`CloakRadiusInCells`) while powered | Raw `Visual_Character(true, house)` gives SHADOWY instead of HIDDEN (`Is_Stealth_Hidden_From`): units can target the object (`techno.cpp` targeting, `aircraft.cpp`); `TechnoClass::Is_Radar_Visible` shows it on the radar as DETECTED_CLOAKED / DETECTED_SUBTERRANEAN with EVA "cloaked / subterranean unit detected"; `TechnoClass::Draw_Post_Render` draws a sensed underground unit's box and health bar. A sensed CLOAKED enemy is **not drawn** on the battlefield by the CPU path. | Not drawn either (follows the CPU). The stealth look of an enemy that is drawn (cloaking or uncloaking) now picks "revealed" by this same cell flag (`StealthEngineClass::Is_Unit_Revealed`). Underground: see gpu_hidden_objects.md. |
| Scanners next to a cloaked unit | `FootClass` movement AI (foot.cpp, "adjacent to an enemy techno that has the ability to reveal a sub": `IsScanner` or `ABILITY_SENSORS`) calls `Do_Shimmer` | The unit shimmers (briefly decloaks), so it is drawn by its cloak stage. | Follows the stage: drawn with the stealth look while the CPU draws it. |
| Scanners next to a cloaked structure | `BuildingClass::Should_Uncloak` / `Is_Ready_To_Cloak` (building.cpp) | The structure uncloaks / cannot cloak: its translucency falls and it is drawn. | Follows `TranslucencyLevel` (2.1). |
| Damage, firing, recloak rules | `TechnoClass::Should_Uncloak`, `Is_Ready_To_Cloak`, the CLOAKING/UNCLOAKING states (techno.cpp) | The unit leaves the cloak and is drawn by stage. | Follows the stage. |
| Allies, observers | `Is_Cloak_Visible_To_Local_Player`, `Session.ObiWan` | Always see it (SHADOWY). | Drawn with the friendly stealth look. |

**Disagreements found and fixed.** (1) `StealthEngineClass::Is_Unit_Revealed` (cloak.cpp) used its own rules: any allied scanner or SENSORS unit within 3 cells, or any allied unit within 1 cell, counted as a reveal. The simulation has no such rule; it now uses the sensed cell flag only. It never made a hidden object drawn (the draw test comes first); it changed the look of enemies the CPU draws while they cloak or uncloak. This function is shared with the view-off path, so that path's look changes the same way. (2) Underground units: the GPU view recorded a tunnelling unit's body (RIPPLE, translucent, depth-tested) like any other unit, so it could take the per-object light and its world-alpha mark wherever a pixel passed the depth test. The CPU picture has it behind the ground. The GPU view now records no body for a unit in `LAYER_UNDERGROUND` (tactical.cpp) and shows what the player may know through the ground mark (gpu_hidden_objects.md).

**Not changed, for the user to decide.** Sensor arrays reveal a cloaked enemy to targeting, the radar and EVA, but the battlefield draw (`Visual_Character` without raw) ignores them, on both paths, so a sensed cloaked tank is not drawn. Showing it (with the stealth look, as "detected") would mean letting the non-raw `Visual_Character` return SHADOWY for a cell the player senses; that form also decides mouse hover and selection (display.cpp), so it is a gameplay-facing change and was not made.

## 3. Water: layered model (rewritten 2026-11-15; built, never run)

Replaces the first water shader (a one-pixel ripple of the tile art plus sparkles), which the user found read as "a distortion effect on the existing texture". The water is now built as procedural layers stacked over the original tile art; the art stays the bottom layer and keeps its own animation. No new art. GPU world view in Modern HD only (`_WaterOn`: view on, not a compare frame); the view-off path is frozen and untouched. Render-only: no simulation state, no simulation random numbers, no read-back. Nobody has seen any of it on screen; every value is a first guess to tune.

### 3.1 Data: the per-cell water field

`gputerrain.cpp` keeps one RGBA8 texel per map cell (512 x 512, indexed like the map's own cell array) and samples it bilinearly in three passes:

| Channel | Meaning |
|---|---|
| r | shore distance of a water cell, cells / FIELD_REACH (0 on anything that is not water) |
| g | waterfall churn: 1 on the water at a waterfall's foot, 0 at FALL_CHURN_CELLS |
| b | mist proximity: 1 on water, 0 at MIST_REACH cells inland |
| a | crater field: 255 under a crater smudge, 100 under a scorch mark, 0 elsewhere |

- r, g, b come from a two-pass 8-neighbour chamfer distance (steps 1 and 1.414) over the whole map, built from `Land_Type()`, `Height` and the tile set. Water is `LAND_WATER` only (ice, beach and everything else are not). Distance flows only between water cells of the same height, so water at another height is shore (a cliff edge between two pools gets a shore line on both sides). Cells off the map (no cell) are neither water nor shore, so the map's own edge gets no foam.
- Rebuilt in full (about 1 to 4 ms CPU, estimate) when: the map is new (theatre change, `GpuTerrain_Invalidate_Theater`), the frame counter goes back (new game, load), or a rolling check finds a change (32 rows per frame are re-hashed: water flag, height, waterfall flag; the whole map is checked every 16 frames). That catches bridges destroyed or repaired. Uploaded only when something changed (1 MB).
- a is refreshed for every cell the terrain pass walks each frame (the cell's `Smudge`, `SmudgeTypeClass::IsCrater` / `IsScorch`), because smudges come and go in play. A cell keeps its value out of view, so an upload happens only when a crater first comes into view or changes.
- Each water diamond's terrain instance carries kind 1 plus its cell (x + 512 y) in the low/high bits of its code (exact in a float, below 2^24); `vs_gputerrain.sc` decodes it and passes the pixel's continuous map position in cells (`v_texcoord3`), so the field is read per pixel with no cell grid. An apron cell (past the map edge) reads the field of the playable cell it copies. The terrain pass reads the field with four bilinear taps 0.35 cells apart (a tent about a cell wide), so neither the bilinear diamonds nor the cell grid show.

### 3.2 Terrain pass layers (fs_gputerrain.sc), in order

Shared functions are in `shaders/water_common.sh` (hash-based value noise with derivatives, the two wave layers, rain rings, the puddle shape), included by `fs_gputerrain.sc`, `fs_worldlight.sc` and `fs_waterfx.sc`, so every pass sees the same moving surface. Patterns are in "ground pixels" (screen x, 2 x screen y), round on the ground and fixed to the map (they do not slide when scrolling). Noise is a fixed hash of position: no tiling repeat.

0. Surface: two drifting wave layers (two octaves each) give a height gradient. Layer A runs with the director's wind (`IonStormClass::Render_Wind`), long crests across it; layer B is turned WAVE_B_ANGLE off the wind, smaller and faster. The second octave of each moves a little sideways and faster, so the surface evolves rather than slides. In rain the slopes steepen (RAIN_ROUGH x rain) and drop rings are added (below). The tile art is still read up to one pixel away along the steepest slopes (ART_RIPPLE_PX, rounded, so mostly 0 px), inside the same diamond; depth keeps the pixel's own z byte.
1. Depth tint: the lit art is multiplied by a tint from shallow (near shore) to deep (open water) by shore distance, at share TINT. Temperate: shallows lighter and greener, open water darker and bluer. Snow theatre (`Scen->Theater == THEATER_SNOW`): colder and greyer. A multiply, so light level, fog and shroud darkness stay as they were.
2. Caustics: a light net (product of two ridged, drifting noise fields, warped by the wave slope) brightening the bottom in the shallows by up to CAUSTIC of its own colour, fading out by CAUSTIC_DEPTH cells and with daylight (none at full night; lights glint in the light pass instead).
3. Wave shading and sky: slopes facing the light (upper left) brighter, away darker (WAVE_SHADE); the sky caught by tilted facets (Fresnel change from flat water, SKY_REFLECT) and a broad sheen on facets turned toward the bright horizon (SKY_SHEEN). Then sun sparkles: a very sharp specular on the wave normal (GLINT_SHARP), so only the steepest facets of the small waves catch it and the sparkles move with the waves; times daylight.
4. Shore foam: two soft, broken lines lapping in and out along the shore distance (not along cell edges, so they curve with the coast): line 1 between FOAM_NEAR and FOAM_NEAR + FOAM_REACH, brighter as it comes in; line 2 FOAM_GAP behind it at FOAM_SECOND strength, out of phase. Each stretch of coast has its own timing (a slow noise offsets the phase). Break-up noise keeps 35 to 100 % of a line. Nothing on the land side of the shore line (shore distance below 0.45). Replaces the old faint shore brightening.
5. Waterfall churn: where the field's g is above zero (below a waterfall), boiling foam at FALL_CHURN, stronger by FALL_RAIN_BOOST x wetness. Uses the foam colour.

Everything added is scaled by the water's own lit brightness ("lit" = pixel luminance / NOMINAL_LUM, at most 1.25), so nothing glows in the dark or under shroud, and fades to nothing at the shore line (SHORE_LO to SHORE_HI). The world alpha still carries WATER_MARK for the light pass.

### 3.3 Reflections (light pass, fs_worldlight.sc)

Water pixels (WATER_MARK, at ground height by the occluder map, as before: bridges, structures and units over water take nothing) compute the same wave normal (`GpuTerrain_Water_Params`, same frame, same clock). Each WORLD or FLASH light (points, tower discs, headlight pools; not lamp flares) is reflected as a specular on that normal toward the light, lifted LIGHT_LIFT leptons above its pool, seen from the isometric camera (power LIGHT_SHARP, strength LIGHT_GLINT x the light's weight there). So structure lights, headlights, tower pools and flashes show as broken, shimmering streaks between the light and the viewer instead of static sparkles; in rain the rings and roughness break them further.

Not done: cloud shadows carried by the waves. The cloud layers are a present-time multiply over the whole picture (`bgfxbackend.cpp Submit_Cloud_Overlay`), drawn after the world; bending them over water would mean changing that overlay shader (water mark and wave normal there), in a file other work was editing at the time. The water's own sky reflection does not follow the cloud texture either.

### 3.4 Rain on water

`IonStormClass::Render_Surface_State` rain (0 on snow maps). Drop rings: one possible drop per RING_CELL ground-pixel grid cell, born at a hashed place and moment, its ring growing to RING_RADIUS and fading over 1 / RING_RATE game frames; RING_DENSITY x rain of the cells hold a drop. The rings bend the wave normal, so they show in the shading, the sky, the sparkles and the light reflections. Waves steepen by RAIN_ROUGH x rain.

### 3.5 Waterfalls

How they exist in the data: four tile sets per theatre named in its INI `[General]` (`WaterfallEast/West/North/South`, `IsometricTileTypeClass`, `WATERFALL_*_COUNT` = 4 each, temperate sets 49, 51, 50, 30: "Waterfalls", "-B", "-C", "-D"), each tile with an attached animation (`TileNNAnim` = WA01X .. WD04X), placed as cells' tiles. The falling water itself is that animation, drawn as a sprite; the tile is the cliff.

Done (identified from the data): the foot of each fall is the water (`LAND_WATER`) within two cells of a waterfall-set cell that stands higher than it (the water above a fall is level with its top, so it is not a foot). From the feet: churn foam in the water below (3.2 layer 5, spreading FALL_CHURN_CELLS through water of the same height), and mist at the foot (3.18; until wave 1600 one soft plume per foot). Both are stronger by FALL_RAIN_BOOST x wetness, so during rain and for the 90 s the wetness takes to dry.

Falling streaks (2026-11-15, built, never run): done in the sprite pass, not here. The waterfall tile's attached animation sprites are tagged in `anim.cpp` (identified from the same four tile sets, via `IsometricTileTypes[t]->Anim`) and `fs_gpusprite.sc` gives their opaque (spray) pixels faster, brighter downward streaks with foam at the lip and foot, stronger in rain and while wet. Details, values and limits (the halo was removed): docs/gpu_foliage_veins.md section 3.

Current round the fall (batch 2, built, not run): `Water_Build_Flow` (gputerrain.cpp) writes a companion RG8 field (`s_waterFlow`, texture slot 7, FIELD_N x FIELD_N, linear) holding a flow vector per water cell (ground axes, 128 = zero, length 0..1). The direction is inferred from the data, not from the tile set's name: each foot cluster keeps the centroid of the higher waterfall cells within two cells of its seeds, and the downstream direction is the unit vector from that centroid to the foot (the cell axes (dx, dy) become ground axes (dx - dy, dx + dy)); the fall's top height is the highest of those cells. Downstream, in water at the foot's height: strength (1 - d / FLOW_DOWN_CELLS)^1.5 (9 cells) times a Gaussian across the current, half width FLOW_WIDTH 2.2 cells plus FLOW_SPREAD 0.22 per cell downstream. Upstream, in water at or above the fall's top height and within FLOW_UP_CELLS 3 (plus the two cells under the fall) of the foot: a pull toward the lip, FLOW_UP_SHARE 0.45 of full strength, fading over the last 3 cells. Only `LAND_WATER` cells are written; the strongest current wins where two overlap. The field is rebuilt with the water field (the same row-signature check, so a changed map or theatre rebuilds it).

In the terrain pass the vector is sampled once per pixel (bilinear texture, so smooth between cells). Where its length exceeds 0.004 the wave surface is read twice, each read at the ground position moved back along the current by phase x FLOW_DISTANCE (130 px at full strength), the phases half a cycle apart (FLOW_CYCLE 40 fifteenths of a second of real time, `RenderInterp::Wall_Seconds`, so GameSpeed does not change how fast the current runs; the waves themselves keep the game-frame water clock) and blended by a triangle weight that is zero exactly when a phase resets, so the pattern never restarts visibly. The gradient is then scaled by 1 + FLOW_TURBULENCE (1.1) x strength (choppy fast water). The churn foam's boil noise is advected the same way, and foam flecks (round noise carried by the current and bent by slow noise, FLOW_FLECK_SCALE 0.026, FLOW_FOAM 0.45; 3.18) appear where strength is above about 0.3 and thin out as it calms. Zero flow takes the old code path, so water away from a fall is unchanged. Uniforms: `u_water[14].z` flow distance, `[15].z` flow cycle, `[15].w` flow field present; `u_waterFlow[0]` turbulence, foam, streak scale, flow clock.

Limits: the current is a distance falloff on same-height water, not a fluid solution: it ignores shore bends and passes through a narrow land strip between two water cells of one height. A fall whose cells are not found next to its foot gets no current. Reflected lights (fs_worldlight.sc) and the puddle / mist pass still read the unadvected surface.

### 3.6 Water effects pass (fs_waterfx.sc)

A new program (vs_glow + fs_waterfx) drawn by `GpuTerrain_Submit_Water_Fx` into the presenter's world view (`VIEW_WORLD_SHOW`), cut by scissor to the same pieces as the light pass (the world view less dialogs), only while the shell backdrop is not dimming the world. Stage 0 (before the light pass): crater puddles. Stage 1 (after it): mist and the mist at waterfall feet (3.18). Both are before the weather grade, the soft shroud and the interface layer, so the grade shades them, the shroud covers them, and the interface (health bars, text, selection, order lines, tracers, sidebar) is drawn after and never touched. Premultiplied blend (ONE, SRC_ALPHA): one draw darkens and adds light. Every pixel is scaled by the light buffer (`_RtLight`: shroud and fog darkness, smoothstep 0.1 to 0.9), so nothing shows under shroud. Inputs captured at prepare: the view, the clock, the mist level, the waterfall mist puffs in view, the crater box.

### 3.7 Rain puddles in craters

See `gpu_weather_surfaces.md` section 9 for the model. Here: the puddle shape is the crater field (a channel) through `Wc_Puddle`; drawn only over the bounding box of the crater and scorch cells in view, only on pixels without an object mark and at ground height (occluder map from `GpuLight_Get_Occluder_Texture`). The light pass reflects lights in the same shape.

### 3.8 Mist over and near water

- Where: the field's b channel at the pixel's ground position (from the world depth, as the light pass), so mist sits over water and thins to nothing MIST_REACH cells inland.
- Shape (2026-11-15, b18): three slabs, 0 to 45, 30 to 110 and 80 to 190 leptons above the cell's ground, each one value noise thresholded into banks. Slab noise is sampled where the slab's mid height meets the pixel's line of sight (screen row shifted by height x ZPixPerLepton), so the slabs sit apart from each other and from the water. Scales MIST_SCALE x 1, 1.55, 2.4; each slab drifts its own way (wind turned 0, +52, -70 degrees; speeds MIST_SPEED x 1, 0.65, 1.35); the second and third are warped by the noise value of the slab below, so the pattern changes shape instead of scrolling. Slab weights 0.55, 0.40, 0.28, combined as 1 - product(1 - density), then capped.
- Height: the pixel's height above its own cell is `wp.z - Occ_Height(wp.xy) - 8` (world depth gives `wp.z`, the occluder map gives the cell's ground or structure top). A slab veils the pixel by the share of it above that height (smoothstep), so a bridge deck (416 leptons up), the units on it and anything over 190 leptons high get nothing, a unit on the shore keeps mist at its feet but not its head, and the veil fades out with height instead of cutting. Nothing here is per cell.
- Soft edges: the height and the object mark (world alpha above 5.5/255, the test the puddles use) are read at the pixel and at two points (5, 3) pixels either side and weighted 2:1:1, so the mist on the water fades out over about 5 pixels toward a deck, pier or hull edge. The blurred slab share is capped at the pixel's own share, so the blur never puts mist on a raised pixel (a deck or a unit on it) beside lower water. Marked pixels (units, buildings, props) take 45 % of the density.
- Body: density also scales by 0.45 at the shore line rising to 1 at 0.75 of FIELD_REACH from it (field r), so it thickens toward open water and thins at banks and piers.
- Light: the colour is the base tint (pale by day, dark blue-grey at night) times 0.5 to 1 by the picture's own brightness there, plus 0.45 x the picture's colour (average of the three taps), so lamps, flashes and burning wrecks on or near the water light it and it is dark where the scene is.
- When: `Water_Step_Mist` (CPU, render-only). A "spell" curve, smooth value noise over the game clock with a knot every MIST_PERIOD / 2 frames, raised by MIST_NIGHT x night and MIST_RAIN x wetness, decides how much mist is wanted (most of the time none by day in dry weather). Nothing while an ion storm or a blizzard rages or above MIST_DUST_OFF dust ("strong wind": the director exposes no wind strength, so these stand in for it). The level moves toward that target with a time constant of MIST_FADE_FRAMES game frames (about 30 s at 15 frames a second), so it fades in and out over tens of seconds and never pops; after a load, a new game or a jump of more than 900 frames it starts at zero and fades in. Still while paused.
- Colour: pale grey-blue by day, dark blue-grey at night.
- Cap: opacity is clamped to MIST_CAP = 0.28 everywhere (the foot mist has its own cap, 0.85, 3.18), so anything under mist keeps at least 72 % of its own colour. Mist still lies over low things at the water's height (units on the shore, low bridges, boats); it no longer draws over high bridges and what stands on them. Before b18 it had no height and veiled the deck and the units on it.
- Waterfall mist: puffs of spray at every fall's foot (3.18; it replaced a single plume per foot in wave 1600).

### 3.9 Clock, grade, shroud, interface, stealth

- Clock: `Gpu_Water_Clock` (tactical.cpp): game frames carried by the render interpolation; still while paused. Every layer, pass and the mist level use it.
- The terrain pass and the water effects come before the weather grade; the soft shroud is drawn after and covers them; the interface layer is drawn after everything.
- Nothing reveals what is hidden: everything is a function of terrain, smudges and weather (all visible map state) scaled by the shroud/fog light buffer or the lit picture. Enemy units the player is not shown are never drawn and write nothing, so they leave no hole in puddles and no gap in reflections. Cloaked units write no depth, so mist and puddles never outline them.

### 3.10 Values (gputerrain.h GpuWaterLook, the only place they are set)

| Value | Chosen | Meaning |
|---|---|---|
| FIELD_REACH | 6 | shore distance stored up to this many cells |
| MIST_REACH | 4 | mist proximity reaches this many cells inland |
| SHORE_LO / SHORE_HI | 0.42 / 0.62 | every layer is 0 / full at these shore distances (cells; 0.5 is the cell edge) |
| TINT | 0.55 | share of the depth tint applied |
| DEPTH_SHALLOW / DEPTH_DEEP | 0.6 / 4.0 | shore distance (cells) of fully shallow / fully deep |
| TEMP_SHALLOW_R, G, B | 1.06, 1.14, 1.04 | temperate shallow tint (multiplier) |
| TEMP_DEEP_R, G, B | 0.78, 0.88, 1.06 | temperate deep tint |
| SNOW_SHALLOW_R, G, B | 1.02, 1.08, 1.08 | snow shallow tint |
| SNOW_DEEP_R, G, B | 0.80, 0.87, 0.98 | snow deep tint |
| WAVE_A_SCALE | 0.025 | layer A wave number, per ground px (about 40 px features) |
| WAVE_A_STRETCH | 0.55 | its wave number across the wind, share |
| WAVE_A_SPEED | 0.012 | its drift, noise units per game frame |
| WAVE_A_HEIGHT | 5.0 | its height, ground px |
| WAVE_B_SCALE | 0.058 | layer B wave number (about 17 px) |
| WAVE_B_ANGLE | 0.65 | its heading off the wind, radians |
| WAVE_B_SPEED | 0.018 | its drift |
| WAVE_B_HEIGHT | 2.2 | its height |
| WAVE_SHADE | 0.10 | brightness swing of slopes toward / away from the light |
| SKY_REFLECT | 0.22 | sky caught by tilted facets, times lit brightness |
| SKY_SHEEN / SKY_SHEEN_SHARP | 0.10 / 24 | broad sky sheen and its sharpness |
| SKY_GLINT / GLINT_SHARP | 0.45 / 220 | sun sparkles and their sharpness |
| ART_RIPPLE_PX | 0.6 | the art's own shift along the steepest slopes (rounded) |
| NOMINAL_LUM | 0.32 | water luminance at full daylight (lit brightness = lum / this, at most 1.25) |
| CAUSTIC | 0.22 | caustic brightening at full |
| CAUSTIC_SCALE / SPEED / SHARP | 0.07 / 0.02 / 5 | its wave number, drift and line sharpness |
| CAUSTIC_DEPTH | 2.2 | gone at this shore distance (cells) |
| FOAM | 0.38 | foam line opacity at full |
| FOAM_NEAR / FOAM_REACH | 0.58 / 0.32 | line's highest reach and how far it falls back (cells) |
| FOAM_WIDTH | 0.07 | line half width (cells, about 3 px) |
| FOAM_RATE | 0.035 | lapping rhythm, radians per game frame |
| FOAM_SECOND / FOAM_GAP | 0.5 / 0.28 | second line strength and distance behind |
| FOAM_BREAK | 0.09 | foam break-up wave number |
| LIGHT_GLINT | 0.9 | light reflection on water per unit of a light's weight |
| LIGHT_SHARP | 48 | its specular power |
| LIGHT_LIFT | 150 | lights reflected as if this many leptons above their pool |
| RAIN_ROUGH | 0.6 | waves steeper by this in full rain |
| RING | 1.0 | drop ring slope at full rain |
| RING_CELL / RING_RADIUS | 26 / 9 | drop grid and largest ring, ground px |
| RING_RATE | 0.045 | drop life per game frame (about 22 frames) |
| RING_DENSITY | 0.55 | share of grid cells with a drop in full rain |
| FALL_CHURN | 0.45 | churn foam at a waterfall's foot |
| FALL_CHURN_CELLS | 3.2 | churn spread (cells; was 2.5) |
| FALL_RAIN_BOOST | 0.8 | churn and foot mist stronger by this at full wetness (foot mist values: fallmist.h, 3.18) |
| PUDDLE_* , SCORCH_DARKEN | | see gpu_weather_surfaces.md section 9 |
| MIST | 0.30 | mist opacity at the densest point, before the cap |
| MIST_CAP | 0.28 | hard cap on the mist's opacity over water |
| MIST_SCALE / MIST_SPEED | 0.0065 / 0.0008 | lowest slab's bank wave number (banks about 150 px) and drift (was 0.0035: now about 2 pixels a second at 15 frames a second) |
| MIST_FADE_FRAMES | 450 | fade time constant, game frames |
| MIST_NIGHT / MIST_RAIN | 0.6 / 0.5 | extra likelihood at full night / full wetness |
| MIST_DUST_OFF | 0.15 | no mist above this dust level |
| MIST_PERIOD | 5400 | length of a mist spell cycle, game frames |
| WATER_MARK | 2/255 | world alpha written on water (light pass) |

Fixed in the shaders (not tuning values): the light direction for slope shading (upper left), the sky and sun reflection directions, the camera direction (45 degrees from the south), foam and mist colours.

### 3.11 Cost (estimates; nothing was measured)

- Terrain pass, per water pixel: four value-noise evaluations with derivatives for the waves, two for the caustics (shallows by day only), two for the foam, one for churn (below falls only), four field taps; in rain four ring cells. Roughly 250 to 350 ALU operations and 6 to 7 texture reads. Half a 4K view in water (about 4M pixels): estimated 0.2 to 0.35 ms on the GPU this view targets. Other tiles: one branch. No water in view: nothing.
- Light pass: four noise evaluations per water pixel in tiles that hold lights, about 20 operations per light there: estimated under 0.1 ms with lights over water; nothing without.
- Puddles: only the box round crater and scorch cells in view while wet; per pixel five texture reads, two noise evaluations: estimated under 0.1 ms for a battlefield of craters, 0 when dry or none in view.
- Mist: while there is mist, the whole world view. Pixels away from water leave after four texture reads. Pixels near water take nine reads (depth x3, picture x3, light, field, occluder) and three noise evaluations (pixels on decks and tall objects leave before any noise): about 1.5 times the old cost, estimated 0.2 to 0.3 ms at 4K when the whole view is near water, less in a normal view; 0 when the level is 0 (most of the time). Not measured. Plumes: a few small quads, negligible.
- Whole batch worst case (half the view water, rain, mist, craters, lights): estimated 0.5 to 0.8 ms GPU, inside the 1 ms budget, but only measurement can say.
- CPU: 32 rows re-hashed per frame (about 16,000 cell reads, estimated 0.05 ms); a full field rebuild 1 to 4 ms on a map or water change (a bridge destroyed); per drawn cell one smudge read; one 1 MB upload when the field changes. Mist level and waterfall feet: microseconds.

### 3.12 Where it can be wrong

- Water is per cell: a shore tile whose cell is `LAND_WATER` but whose art holds some land gets the layers on that land part up to the shore line (the field fades every layer to 0 at the cell edge toward land, not at the drawn coast). A shore tile classed beach gets nothing even on its water part, and the foam then runs along the cell edge, which can be half a cell off the drawn coastline.
- The shore distance is between cell centres: very narrow inlets (one cell) never get beyond "shallow".
- Lit brightness is estimated from the art's own luminance (NOMINAL_LUM): unusually dark or bright water art changes how strong the added light is.
- The puddle shape is centred on the crater's cell, not on the crater's art; a crater drawn off its cell centre gets an off-centre puddle.
- Craters under structures: the puddle is drawn only at ground height without an object mark, so a building over a crater hides it; but pixels the light pass does not mark (flat overlays at ground height, animations, debris) can take a puddle's darkening and sheen, as they can take wet pavement.
- Mist height depends on the world depth giving a true height for a pixel: it does for terrain and for sprites drawn at their own height (units on a deck). If a bridge deck's own sprite writes the depth of its ground cell without its 416 lepton lift, the deck takes mist wherever it is not marked as an object. The CPU draw (`CellClass::Draw_Overlay`) gives the deck a depth offset of `-2 - LEVEL_PIXEL_H_1 x (Height + BRIDGE_CELL_HEIGHT)`, so the lift is in its depth there. Built, not run: this was not checked in game.
- The occluder map holds structure tops on a structure's footprint cells, so a structure's own pixels measure a height of about 0 against it and take the mist at the marked 45 %, as they did at 100 % before b18.
- A low bridge at water level has a height of about 0, so only the object mark (45 % density) and the soft edge separate it from the water; it stays veiled in a thin layer when its pixels are not marked.
- The ground reference is the pixel's own cell, not the water level: mist rises over inland cells (within MIST_REACH) at their own height, and a cliff top above the water carries mist at its own level.
- The mark taps and the lit colour read the picture three times at (0,0), (5,3), (-5,-3): the lit colour is a small blur, not the exact pixel.
- Falling streaks on waterfalls and cloud shadows carried by the waves are not done (3.3, 3.5).

### 3.13 Shores and the foot of a fall (b23-static-water, 2026-11-16; built, not run)

**Measured (the user's waterfall clip, frames 31 to 78, the first 30 are a frozen picture; mean absolute frame difference, grey levels).** Codec noise floor on static land 0.1 to 0.2. Upper lagoon 0.7 to 1.2. Open pool 0.4 to 0.9. A band of water-coloured shore art along the right-hand bank, from the fall's foot to the road, about 25 to 45 clip pixels thick (the clip is not 1:1, roughly one to one and a half cells): 0.1 to 0.3, equal to the noise floor, so completely still. The pool at the foot was no livelier than the lagoon above the fall (frame difference about 0.5 over the whole pool, no gradient toward the foot). Brightness is not the cause: the still band is lighter (mean 35) than the pool (27).

**Cause.** The bank art is a shore tile (blue and sand mixed) whose cell is `LAND_BEACH`. Only `LAND_WATER` cells got kind 1, so the whole tile, blue pixels included, was drawn as plain art. Nothing in the water shader damped it: `wshore` is 1 from 0.62 cells in. Inferred from the picture and the code; the cell classes were not read from the map. The pool had no stronger motion than other water because the waves were the same everywhere and the current only advects them.

**Review finding (tile data).** The theatre's water art is not only on `LAND_WATER` and `LAND_BEACH` cells. Read from the extracted temperate TMP headers: the Cliff/Water pieces (`WaterCliffs`, WCLIFF, 28 sets) are rock on every subtile, and their height-0 diamonds are mostly water at the cliff foot; the waterfall sets (W-A to W-C) are rock too, and their height-0 and height-4 diamonds include plain water diamonds at the foot and at the lip. The shore pieces are 140 beach, 29 water and 12 clear subtiles. So the still water along a rocky bank and at a fall's foot can be rock cells as well as beach cells.

**Changes.**
- Shore tiles: a cell with a water cell in its 8-neighbourhood gets terrain code kind 33 (`GpuWaterLook::SHORE_CODE`; `_WaterShore`, built in `Water_Build_Field`) when it is beach, or rock in a Cliff/Water or waterfall set. Beach and cliff/water cells become K_SHORE (land in every distance, covered by the flow field); waterfall cells stay K_FALL, so feet and churn are found as before. The field's r on these cells is SHORE_BAND 0.9 cells, so it joins the water's r (1 on the first water cell) without a step. The shader runs the water layers on them weighted per pixel by the art's blue share, `(b - r) / (r + g + b)`, smoothstepped from SHORE_ART_LO 0.04 to SHORE_ART_HI 0.16. Measured on the temperate art: water pixels 0.27 to 0.46, sand, clear ground and cliff rock -0.33 to 0; in the user's night clip the lit pool water is 0.21 to 0.36 (10th to 90th percentile). So sand and rock stay still and blue pixels move, with no cell edge. The art is not shifted on these tiles; the water mark for lights is written only where the weight exceeds 0.5. The ground normal and ambient darkening still apply. The falling sheet itself is the tile's extra image and is untouched.
- Not in the snow theatre: snow on the shore art scores 0 to 0.16, the same as the snow water (0.11 to 0.15), so no threshold separates them; shore tiles there are drawn as before.
- Waves near shore: wave height is NEAR_AMP 0.8 at the shore line, rising to 1 at NEAR_AMP_CELLS 1.5 cells (smoothstep from 0.5). Foam laps as before.
- The foot of a fall: waves are 1 + FALL_CHOP 1.0 times higher in the churn zone, fading with it; FALL_CHURN_CELLS 3.2 (was 2.5); outward ripples run across the churn zone: a wave of FALL_RIPPLE_WAVE 6 rad per cell, slope FALL_RIPPLE_SLOPE 0.32, travelling out along the churn field's gradient (the flow direction where that is flat), one period per half FLOW_CYCLE (1.33 s, so about 0.75 cell a second, real time like the current). The current itself is unchanged (9 cells, decaying).
- Uniforms: `u_waterFlow` is now 3 vec4 (see fs_gputerrain.sc).

**Limits.** Still drawn as plain art: the water in a cliff's or cave's extra image, Water slopes and Water Caves pieces, clear-typed shore subtiles, and all shore art in the snow theatre. The water cells next to a shore tile shift their art by up to a pixel and the shore tile does not. Lit colour enters the blue share, so a strongly tinted map light moves the split a little. Ripples are not a wave solution: they ignore walls.

### 3.14 Sea state: waves in wind and storms (waves-1230; built, not run)

One value, the sea state 0 (calm) to 1 (storm), drives the water. Pure logic in code/seastate.h (tests/seastate): target =
1 - (1 - wind) (1 - 0.55 rain) (1 - 0.9 ion) (1 - 0.5 dust), where wind is IonStormClass::Render_Wind_Storm, rain the falling
rain of Render_Surface_State, ion Render_Ion_Storm, dust Render_Dust_Level. It eases on the water clock (game frames, still
while paused): rise 90 frames, fall 150 frames, restart at the target after a jump. The wind direction is the weather's fixed
one (Render_Wind); nothing in the weather moves it. Presentation only; nothing is saved or read by the simulation.

Effects (constants GpuWaterLook SEA_*; every one is 0 at sea state 0, and the wave time offset is 0 until the first storm):
- Waves: layers A and B up to 1.6 times higher; two added chop layers (with the wind and 0.9 rad across it, wave numbers 0.13
  and 0.092, faster), modulated by slow gust patches so the pattern is irregular; the extra wave clock runs up to 1.9 times
  as fast and is carried over, so the surface never jumps when the sea eases. Wc_Surface takes the sea terms; the light pass
  uses the same surface (GpuTerrain_Sea_Params, u_wlSea).
- Colour: darker by 0.22, greyer by 0.25, shallows tinted 0.5 toward deep water, caustics lost 0.85, sun glints 0.75 weaker,
  sky reflection and sheen 0.35 weaker and greyer; an ion storm tints the sky reflection, crests and foam by 0.5 in the
  storm kind's colour (violet or Tiberium green).
- Foam: whitecaps on crests steeper than 0.45 and foam streaks along the wind from sea 0.30 (full at 0.75); shore foam 0.9
  brighter, 1.2 times the reach, 0.8 wider; spray flecks at shores the wind blows onto (field gradient against the wind),
  within 1.4 cells of the shore, above sea 0.3.
- Lightning: the weather flash (IonStormClass::Render_Lightning_Flash, 0 with Reduce flashes) lights whitecaps and steep
  crests by up to 0.45, not under shroud.
- Size of the water body: replaced by the body class of 3.15 (the first version used the largest shore distance among the
  pixel and four field taps 2.5 cells away). Rivers and ponds respond less; ice (ground shading) never waves; waterfall flow
  and foot effects run on the same sea.
- Rain rings already scale with rain (3.4). Bridge piers have no data in the field, so no extra wash there. Grass and flora
  sway take sea x 0.75 as a storm target beside the wind term (Ground_Step), so they agree with the water.
- Cost per water pixel: calm about a dozen multiplies; above 0.002 about twice the wave surface (four more Wc_Noised), four
  extra field taps, four noise reads for whitecaps; spray adds four taps and two noise reads within the shore band. Not
  measured.

### 3.15 Water bodies, size scaling and river currents (waves-1230; built, not run)

The owner asked whether the waves could follow the size of the body of water, and whether a river that reads as a river and
ends in a waterfall could flow toward the fall instead of with the wind. Yes, at the cost of one analysis per map load. The
logic is pure and lives in code/waterbody.h (tests/waterbody); gputerrain.cpp feeds it and packs the result. Presentation only:
the simulation never reads it, and it is deterministic from the map (no random numbers, no clock).

Analysis (`WaterBody::Analyse`, run inside Water_Build_Flow whenever the water field rebuilds: new map or theatre, a frame
counter that went back, or the rolling row check seeing a water, height or waterfall change; nothing per frame):
1. Bodies: eight-connected water cells at one height get one label, so a diagonal channel one cell wide is one body, and water at
   another height (above or below a fall) is another body.
2. Shore distance inside each body (chamfer, steps 1 and 1.414; any cell that is not that body is shore, the map edge is not),
   then the local half width: the widest shore-to-shore circle that covers the cell, taken from the ridge of the distance and
   capped at 14 cells (open water). Width in cells = 2 half - 1.
3. Class 0..1 = the smaller of a width scale (log2(width / 1.5) / log2(16): 1 cell 0, 3 cells 0.25, 6 cells 0.5, 12 cells 0.75,
   24 cells 1) and an area scale (3 cells 0, 900 cells 1). A one-cell stream reads 0, a 3-cell river 0.25, a 6-cell river 0.43,
   a 5 by 5 pond 0.37, a 15 by 15 lake 0.76, open sea 1. The body's shape (cells / (pi max half^2): about 1 open, large for a
   stream) is kept as a second value.
4. Channels: runs of cells with half width up to 3.5 whose cell count is at least 2.5 pi half^2 (a pond is not one, a short stub
   off a lake is not, a canal or moat is). Flow is solved per channel with Dijkstra over the channel's cells:
   - a waterfall's lip inside the channel (a cell within 3.1 cells of the lip, found from the fall tiles' upstream edge in
     Water_Build_Field): the sink; the current runs down the distance to it, quickens to full speed over the last 4 cells and
     turns to the fall's direction in the last 3;
   - else a waterfall's foot in the channel: the source; the current runs away from it;
   - else exactly one mouth (cells next to wider water of the same body): the outlet; the current runs into the lake or sea;
   - else (no mouth, or two or more: a strait has no outlet) a gentle current along the run's long axis (principal axis, only if
     the long axis is at least 4 times the short one), away from the end with the lower ground-x (screen left), ties by
     ground-y. The sign is fixed by the map, never by the wind. A ring-shaped moat has no long axis and stays still.
   Direction = the least-squares slope of the distance round each cell, smoothed twice over the channel's 3 by 3 cells. Speed =
   0.6 x 3 / width clamped to 0.4..0.9 (narrower runs faster), 0.4 flat for the gentle axis current. The 0.4 floor keeps the
   current ahead of the waves' own wind drift (about 0.5 to 0.9 ground px per game frame; 0.4 of the current is 1.3), so the wind
   never reverses the apparent flow. Lakes and open sea have no current.
5. Store: the flow texture (512 x 512; it was RG8, the fall currents) is now RGBA8: rg = current in ground axes (a fall's and a
   river's, the stronger per cell), b = class, a = shape. A cell next to water borrows the largest class of the water beside it
   (shore tiles' blue pixels, the shore line). The light pass binds it on stage 8 (s_wlBody).

Shader (fs_gputerrain.sc, fs_worldlight.sc): one read of that texture gives the class and the current (the terrain pass read it
for the current already). It replaces the sea-state share that used 4 extra field taps in the terrain pass (storm only) and 5
field taps in the light pass: the terrain pass now has no extra tap and the light pass one. Sea state share = 0.25 + 0.75
smoothstep(0.15, 0.95, class). Wave size and wavelength: layer A (the long swell, features of about 40 px) is multiplied by
0.35 + 0.65 c and layer B by 0.75 + 0.25 c, with c = smoothstep(0, 0.9, class), so small water has only short, low ripples; the
chop layers, whitecaps, foam and glints already follow the share. Wave numbers are not changed by position (a wave number that
varies over the map would stretch the noise into fine grain at every body edge), so the long layer is faded instead. Open water has
c = 1, so calm open water is as before; a river differs from before in calm weather only by lower, shorter waves.

Current on the surface: the existing two-phase flow map (two samples of the surface carried along the current, half a cycle
apart, blended by a triangle weight, so the pattern never stretches or pops) now also runs wherever the current is above 0.004,
which costs one extra wave evaluation per river pixel, as in a fall pool. Foam streaks along the current appear from speed 0.3 and
strengthen with it, so a gentle current shows few and a fast narrow one many. A fall's own current (the foot and the pull to the
lip) is unchanged and merges with the river's by strongest wins. The light pass reflects the wave surface without the current (as
it did for falls); only the terrain pass drifts.

Choices and limits: a river with no fall, step or single outlet gets the gentle axis current in the map-fixed direction when it
has a clear long axis, and none otherwise (moat, loop, blob). A river wider than 6 cells becomes lake-like and loses its
current. A river broken by land is two channels (bridge cells are still water cells, so a bridge does not break it). Ice is ground
shading, never a water cell. Shore tiles that are half water count as land in the analysis, as in the shore field, and borrow
the class one cell inland. Cost at load: 15 ms for a mixed 512 by 512 test map and 18 ms for 512 by 512 of open water (Release test
build on the dev machine, printed by the unit test); per pixel, the terrain pass reads the texel it read before, and a river pixel adds
one wave evaluation. Nothing was measured on a GPU or seen on screen.

Hidden analysis view: `[Debug] WaterAnalysisView=yes` in SUN.INI tints water by class (red stream, orange river, yellow pond,
green lake, blue sea) and draws a white arrow in every cell with a current (longer when faster). It is classified as excluded in
manual/data/ini-read-exclusions.yaml. There is no new option: the water options are unchanged.

### 3.16 Shore cells, snow shores, reflection reach and ice (wet-1300, wave 1400, 2026-12-04; built and seen at 4K)

**Unaffected cells (owner shots 07a, 07c).** The water field and the terrain walk took water from `CellClass::Land_Type()`. The rules
replace it: with `CliffBackImpassability=2` (stock rules) a water cell whose neighbour (0,-1), (-1,0), (+1,+1), (+2,+2), (-1,+1) or
(+1,-1) stands four levels higher becomes `LAND_ROCK`, so the water at the foot of a high cliff or bridge abutment drew no waves,
no reflection and broke the reflection pass's block cover; a low bridge makes its cells road. Now `Water_Tile_Land` (the tile's own
land type) decides water in `Water_Build_Field`, `Water_Row_Signature`, the tile walk and `Ground_Cell_Kind`. Shore candidates are also
the shore pieces of any land type (12 to 14 percent are clear or water) and the rock pieces of the open water set; ice never.

**Snow shores (owner shot 14).** `_WaterShore` is built in the snow theatre too. Its art is told apart by the unlit table row (row
32) of the pixel's palette index, not the lit colour: `Snow_Water_Art` in fs_gputerrain.sc, water = (b - r) / sum above 0.06 to 0.10,
(b - g) / sum below 0.08 to 0.10 (ice shadow is bluer than green) and luminance below 0.36 to 0.46. Measured on the theatre palette:
water tiles 0.97 water, shore pieces 0.36, cliff/water pieces 0.08, plain cliffs 0.04, clear and rough 0. A snow shore keeps its natural
ground look (the shader draws its diamond as kind 2, its extra images keep the tone code, its field tone stays TONE_PLAIN); only its
water pixels take the water layers, the ripple, the water mark and so the reflections. The lapping foam on a snow shore follows the
painted bank: `Snow_Bank_Near` reads the land share of 12 art texels in three rings (3, 5 and 10 px, 2:1) inside the diamond; the
lines run across that nearness with the lap phases, plus a thin wash against the bank. Water tiles keep no lapping lines in snow.

**Cost.** Snow scene (desolar, 4K): +0.4 to +0.5 ms GPU with reflections on, none with them off; canyon scene: none.

**Reflection reach (07a, 07b).** REFLECT_REACH 260 -> 520 px (24 search taps, was 20; two more on open water); the fade starts at
REFLECT_FADE 0.6 of the reach (was 0.55) and over REFLECT_FADE_TOP 64 px below the view's top (was 24). The copy test
(`GpuTerrain_Mirrors_Near`) is moved by the scroll since the last prepared frame, whose blocks it reads, and the copies'
target is marked invalid on every early return of `GpuSprite_Submit`.

**Ice (P7a).** REFLECT_ICE 0.22 -> 0.09; no wave or ring slope (as before); the random grain is replaced by an 8-tap blur of radius
REFLECT_ICE_BLUR 6 px at the foot growing to 18 px at the end of the reach, and a 6-tap blur of the unit copies.

### 3.17 Bridge heads, rocks in water and water pieces (water-1502, wave 1500, 2026-12-05; built and seen at 4K)

**Bridge heads (owner shot 22, sup_bh_r 190:122).** Two causes. The cells at the foot of a high or train bridge head (the lowest
cells of the `Bridges` and `TrainBridges` sets) are rock with water painted on them; they were no shore candidates, so the water there
was plain art and mirrored nothing, and the abutment's image falls exactly on them. And the bridge head's extra images paint the
deck's end with the z data of a level surface; as terrain a level surface is a plateau top and is never mirrored, so the deck's image
stopped where the deck sprite ends. Now `Water_Piece_Tile` (bridge heads, train bridge heads, `WaterCaves`, and the water slope sets,
found by the file names `wslope` and `mwslop` because no theatre key names them) makes such a cell a shore candidate when water or a
shore piece of its own height lies beside it; the terrain pass marks a bridge head's extra image in the G-buffer (A = 32 + 1; the
light pass reads only A / 32), and `Refl_Kind` 3 mirrors its upright parts as terrain and its level parts as a deck (the deck
sprite's rule: placed by height, shown at 0.6 as its underside).

**Water painted in extra images.** The extra image of a shore cell (cliff/water, cave, bridge head or slope piece; never a fall)
carries kind 37, 38 or 39 (drawn as 0, KIND_FIRST or the bridge head kind 35). Its pixels whose unlit colour is water
(`Shore_Extra_Water`: the shore piece test, or `Snow_Water_Art` in snow) and which lie no higher than their cell's ground (the depth
key's ground row less the pixel's row, at most the cell's lift plus 1.5 px; a face's pixels stand above it) take the water layers,
the water mark and so the reflections, reading the field at their cell and without the art ripple. The rock keeps its face shading.

**Shore pieces without open water.** A shore piece beside another shore piece of its own height is a shore cell too, so a stream or
shallows painted on shore pieces alone (GDI 6B, GDI 10A) get the water layers; before, a shore cell needed a water tile beside it.

**Rocks in the water (owner shot 23, GDI10A 112:39).** The water set's tiles that paint a rock (water 07, 08 and 14 in temperate:
a sub-tile of rock land) are drawn as shores (only their water pixels move), with kind 40 and the rock's pixels marked in the
G-buffer (A = 32 + 2). The rock is flat art with no height, so the reflection pass (kind 5, only over the screen blocks round those
cells, REFLECT_ROCK_REACH 40 px below each) mirrors it about the line where it meets the water: a water pixel d rows below that line
shows the rock's pixel d rows above it, moved by the waves like the rest of the reflection (up to 24 rows).

**Cost** (3840x2160, zoom 1, noon, clear, 900 frames, 3 alternating rounds, medians of run means, against 26.12.2 which also
lacks 3.16): coast with the bridge (sup_bh_r 190:122) GPU 5.336 -> 5.359 ms, river with falls and rocks (GDI10A 112:39) 4.798 ->
4.874 ms; CPU frame (`body`) not longer (7.82 -> 7.63, 9.49 -> 9.58 ms, within run noise); `field_update` +0.05 to +0.07 ms.

**Source mask.** `[Benchmark] ReflectDebug=1` draws over the whole view what the reflection can take from each pixel: grey upright
terrain, blue-grey upright sprites, yellow level decks, orange water rocks, magenta units without depth, dark blue mirroring surfaces,
red or green non-level pixels it does not take, black level ground.

### 3.18 Current foam flecks and mist at the foot of waterfalls (fallmist-1603, wave 1600, 2026-12-05; built and seen at 4K)

**Straight streaks below falls (owner shot 28, pockets 99:116).** The current's foam term in `fs_gputerrain.sc` drew noise stretched 8x
along the current's heading, turned about the world origin. Ground coordinates are near 10000 px, so a heading change of 0.1 rad across a
cell swept the noise by about 26 noise cells: rows of thin straight lines fanning out from a fall's foot and marbled bands where the
current bends along a shore. Rivers with a current had them too. The term now draws round noise, never turned, read where the current
has carried it from (the two-phase flow advection) and bent by slow noise: foam flecks drifting with the current (FLOW_FLECK_SCALE 0.026
per ground px, threshold 0.56..0.80, FLOW_FOAM 0.45). The waves and the churn foam keep their flow advection.

**Foot mist (owner shot 29).** Replaces the single plume per foot. `code/fallmist.h` (tested in `tests/fallmist`): every cell of a fall's
lower rows (a waterfall-set cell under a higher top: the rows whose art paints the plunge foam) is a source with 4 puffs at any time.
A puff is a function of `RenderInterp::Game_Seconds()` and hashes of its cell only, so the mist keeps no state, stands still while paused,
follows the game speed and is the same on every machine: life 7 s (0.8..1.25x), born over the cell and 0.25 cells downstream (away from
the fall's higher cells within two cells, so falls whose pool is painted by shore pieces and have no water-tile foot get mist too), drifting
0.2 cells/s out over the pool and 0.08 cells/s with the wind (double in a gale), rising up to 30 px, radius 36 world px growing by 0.8x,
opacity 0.28 at the peak, in over 15 % and out over the last 60 % of its life. `Water_Mist_Puffs` (game thread, per frame) skips a source
whose puffs cannot reach the view. `fs_waterfx.sc` kind 2 draws each puff as the mist banks' wisp (fs_weather.sc kind 8 outline,
`Atmosphere::Wisp_Reach` quad), irregularity 0.6, lumpier inside, its noise churning at 0.006 per game frame; it stands like a sprite at
its ground row over the pool (the falls behind are veiled, anything nearer than both that row and the pool under the pixel thins it over
4..24 rows), is masked per pixel by the light buffer (shroud, fog), and is tinted by the hour and by three taps of the lit picture around
it (lamps, flashes). `u_wfMist2`: x night, y 1 + FALL_RAIN_BOOST x wetness, z irregularity, w churn speed. Option: on unless the Weather
row is Off. Cost: see `progress-fallmist-1603.md`.

### 3.19 Water depth: the bed under shallow water and the waterline on vehicles (waterdepth-2202, wave 2200, 2026-12-10)

`[Video] WaterDepth=` (default `yes`, the "Water depth" row in WORLD AND EFFECTS) turns both parts on; true colour only.
Render-only: nothing here is read by the simulation.

**Fine depth field** (`waterdepthfield.h`, `gputerrain.cpp` `Water_Depth_Build`). Four texels a cell (2048 x 2048 R8 over
the map's cell array). A texel holds the distance in cells from its centre to the nearest bank plus that bank's head start,
clamped to `RANGE` 4 cells (255). Sub-samples are classified per (tile, sub-tile) from the tile's art (`WaterShore::Art_Water`
over a 5 x 3 px box, the snow test in the snow theatre) and cached for the theatre. Head starts: the dry art of a `ShorePieces`
tile is a beach (0); a rock in a water tile 0.35; everything else that is not water is steep (1.5): cliff/water pieces, bridge
heads, caves, waterfalls, ice, ice floes (water-bound terrain objects), the map's edge, water at another height. A bank texel
holds its own head start, so bilinear reads next to a steep bank stay deep. Texels outside the box round the water and shore
cells hold 255. Two chamfer passes, flowing only between water texels of one height. Built at the end of the water field's
kind pass on a new map or theatre; when the rolling 32-row check finds a change (a bridge destroyed or repaired) only the
changed rows plus `REACH_CELLS` 5 are rebuilt and uploaded. The CPU keeps the field and a water-texel mask for the waterline.

**Where it lives on the GPU.** The terrain shader has no free sampler. The field shares slot 9 with the cell heights:
`s_cellHeight` is one R8 2048 x 2560 atlas, the heights in rows 0..511 (columns 0..511, `CELL_H_UV` scales every height
read), the depth in rows 512..2559, read with four point taps. Slot 6 (`s_aoField`) is left to the contact darkening.

**Bed** (`fs_gputerrain.sc`, after "1. Depth tint"): `see = (1 - smoothstep(0, BED_REACH, depth - 1/8)) * strength *
(1 - sea roughness) * (1 - BED_RAIN * rain) * art water share * edge fade`, `rgb = mix(rgb, bed * lit, see)`. `lit` is the
water pixel's own lit brightness, so the bed follows day, night, storm light and the art's speckle. The bed lies under the
sea state, caustics, waves, foam, the water mark and the reflections. Values (`GpuWaterLook`): `BED_REACH` 1.25 cells,
`BED_RAIN` 0.6, bed colour wet sand (0.40, 0.36, 0.25), desert (0.50, 0.44, 0.31), snow gravel (0.26, 0.26, 0.25);
strength `[Video] WaterDepthStrength=` (INI only, default 0.8).

**Waterline** (`waterline.h`, `tactical.cpp` `Gpu_Waterline_Begin`, `GpuSprite_Set_Waterline`, `fs_gpusprite.sc`). A ground
vehicle (not sinking, not on a bridge, not in limbo, not a quarter level or more in the air, not a hover unit) whose centre
stands on a water texel of depth over 0.05 cells tags its records with a line `min(2 px x depth, 3 px)` over its base. A GPU
voxel record (per-pixel lift: a voxel's height over the base is 3/4 of its lift) takes the water's colour below the line:
`mix(colour, luminance x (0.30, 0.45, 0.58), cover)`, cover 0.45 under the line to 0.80 at the base, and a 1 px foam line
just below it. Only the colour changes: coverage, depth, blending and the light pass's vehicle mark are the vehicle's own,
so the reflection (`fs_waterfx.sc` kind 3, from the world colour) carries the same pixels with no gap. The data is the
fourteenth parameter texel (`DATA_TEXELS` 14). Vehicles drawn on the CPU path (sinking, or while unit light shadows are
recorded near lights at night) and every other record take none.

**Limits.** Infantry are not tagged. Wrecks and sinking units keep their row clip. A second world view would read the same
map-space field. The bed colour is one per theatre/environment, not the colour of the nearest bank.

### 3.20 The glint follows the clock (glint-5201, 2026-12-15)

`waterglint.h` (pure, tests/waterglint) gives the light's place and strength; `tactical.cpp` fills it from `Render_Daylight_Look`
(LowSun, MoonPhase, Cover) and `gputerrain.cpp` sends it in `u_waterSky[0].w`, `[2].w`, `[3].w` and `[4]` to `[7]`.

- Direction: at 12:00 the old fixed vector (-0.501, -0.751, 0.431). It turns clockwise by SWING 13 degrees and sinks by up to
  DROP 6 degrees over ARC_HOURS 7 either side. The moon takes the same arc over its twelve hours.
- Moon: rises at 06:00 + 3 h x phase, fades over MOON_FADE 1.5 h at both ends, and shows only between the end of the sun's
  path (19:00) and its return (05:00). Strength is still MOON_GLINT x lit share x night.
- Level water: the mirror term is `d * Spread + 1 - Spread`, with Spread set so that level water reflects what it did at the
  old direction (about 0.08 of the peak). Gain (at most 1) takes back the facets that come nearer as the light turns. The
  sparkles have their own Spread and Gain, which hold their number near noon's. Calm waves carry at most 1.2 x (path) and
  1.3 x (sparkles) the old mean; the peak cannot exceed the old one except by the band below.
- Light path: a weight of about 0.72 to 1.26 over the part of the view shown (BAND, BAND_MEAN, BAND_NARROW), wide and soft toward
  the light, its sides shifted by the wave normal. It acts only on what a facet reflects above level water. The terrain pass
  redraws the whole view every frame, so the term has no seams; it follows `Camera_Zoom_Shown`.
- Weather: Cover = 1 - 0.8 x the strongest of cloud, precipitation, dust, ion storm, fog (without an environment's standing
  haze) and the atmosphere's rain and dust. The shader takes the smaller of Cover and the sea state's dulling, not both. The
  low sun's path no longer takes the weather through the shadow length, so heavy weather at dawn and dusk leaves a fifth.
- Without the hourly clock: the old direction and strength, no band, no weather term. `u_waterSky[2].z` is still the old LowSun; grass reads it.

### 3.21 Water light diffusion (water-diffusion, 2026-12-25; built, seen at 1440p)

Replaces the flat orthographic water glint (`Wc_View()`) with localized three-tier GGX light diffusion over shingled capillary ripples, driven by the existing `WaterGlint` clock and shadow occlusion. Render-only; no simulation state or uniform-buffer growth.

- **Virtual telephoto view cone** (`waterglint.h` `DIFF_*`, `View_Dir`; `water_common.sh` `Wc_Iso_View`): sweeps `vdir` smoothly across the shown viewport (`vp` in `[-1, 1]^2`, `DIFF_FOV_Y = 0.40`, `DIFF_ASPECT_SCALE = 0.68`, `DIFF_ASPECT_MAX = 1.18`) from an orthonormal basis angled gently toward the sun arc (`DIFF_VIEW_0 = (0.382, 0.806, 0.452)`), so sunlit and moonlit water forms a localized luminous swath that shifts east-to-west by hour and fades to cool slate-blue outside the cone.
- **Dual-scale wave normals** (`water_common.sh` `Wc_Capillary`; `fs_gputerrain.sc`): damped macro swell (`wgrad * 0.12`) drives the smooth broad diffusion cushion (`nrm_swell`), while `wgrad * 0.42 + cap_grad` (two crossed anisotropic capillary layers, flow-advected on rivers) drives crisp shingled ripples at 1x and 2x zoom.
- **3-tier GGX diffusion & shadow cutouts** (`water_common.sh` `Wc_Ggx`; `fs_gputerrain.sc`): normalized Trowbridge-Reitz lobes at `alpha = 0.40 / 0.21 / 0.092` (sun) and `0.42 / 0.22 / 0.095` (moon) with grazing Schlick Fresnel boost, albedo-decoupled `spec_vis` (still gated by shroud/fog `light_val` and low-luminance blackout), soft exponential highlight shoulder, and direct occlusion by `sun_vis = 1 - sun_shade_ao` (`Sun_Cast_Occlusion` + `Sun_Deck_Cover`) so bridges and cliffs carve sharp shadows through the swath and caustics.
- **Palettes, weather & reflections**: `u_waterSky[7]` packs `DIFF_STRENGTH * Dev_Look(DEVLOOK_WATER)`, `DIFF_FOV_Y`, `SunUp`, and `MoonStrength`. Twilight warmth (`twilight_low`) holds copper-amber to champagne-gold through dawn/dusk on temperate and desert maps, `TERRAIN_SHEETS` (Pacific Northwest) preserves cool jade-bronze depth with coastal amber-champagne highlights and preserved capillary ripples in narrow streams, and `TERRAIN_SNOW` (`u_water[7].w > 0.5`) uses a cooler arctic rose-slate base and pale winter apricot-champagne sheen with preserved capillary ripples in narrow ice channels. Overcast rain, snow, and ion storms suppress both broad and sharp tiers (`weather_broad = clear_sky^2 * 0.85 + clear_sky * 0.15`, `weather_sharp = clear_sky^2`). Planar reflections (`fs_waterfx.sc`) ease back to `0.45x` opacity on peak sunlit water (`under_lum` 0.24..0.62) while keeping full strength in shadow.
- **Measured (2560x1440, `run_isolated.ps1`, 0 violations)**: `sup_bh_r` 190:122 `median_gpu` `3.285 ms` vs `3.30 ms` baseline; `tread_l` clear snow sunset `3.37 ms`; `pentagrm` sand shore `2.92 ms`; `sup_bh_r` IonStorm `5.09 ms`; 2x zoom `1.42 ms`.

## Wake sprites in the GPU view


The classic Wake animation sprite is not drawn on GPU frames beside a unit that has a shader wake (amphibious hulls, hover craft, levitating craft); see gpu_combat_effects.md section 14.1.

- Light wind storm (b36-wind-storm, 2026-11-16, built, not run): while a wind spell blows (weather_audit.md, "Light wind storm") the wave heights WAVE_A_HEIGHT and WAVE_B_HEIGHT are multiplied by 1 + WIND_CHOP (0.55) x wind, the shore foam opacity by 1 + WIND_FOAM (0.45) x wind and the foam line's fall-back reach by 1 + WIND_FOAM_REACH (0.35) x wind (gputerrain.cpp `Water_Fill_Params`, so the light pass's reflections follow), and the mist is driven away between wind 0.125 and 0.25 (`Water_Step_Mist`, WIND_MIST_OFF 0.25). Wave speeds are unchanged. `GpuTerrainView::Wind` carries the level (tactical.cpp).
