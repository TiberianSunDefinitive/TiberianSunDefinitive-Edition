# GPU world view: weather on surfaces (2026-11-15; built, never run)

Wishlist items: "pavement/roads glistening in the rain", "temporary weathering of mechanical units and structures during weather events", "cloud layer shader". A session at about 03:20 to 03:39 on 2026-11-15 started them and ran out of usage mid-edit. It left the surface state (section 1), the fair-weather clouds (section 4) and stealth on buildings (section 5), with no document. A scheduled run later the same day wrote the consumer side (sections 2 and 3), made one fix to the clouds, and wrote this file. Nobody has seen any of it on screen; every value is a first guess to tune.

Everything here exists only on frames the GPU draws the world (GpuSprite_Skip_Cpu: world view on, not a compare frame) in Modern HD. View off, compare frames, parity frames and Classic are unchanged. Render-only: no simulation state, no saved state, no simulation random numbers, no read-back.

## 1. The surface state (ion.cpp, as found)

`IonStormClass::Render_Surface_State(float & wet, float & rain, float & snow, float & dust)` (ion.cpp, declared in ion.h) returns four values, each 0..1:

| Value | Target it moves toward | Builds over | Fades over |
|---|---|---|---|
| wet | precipitation / 600, capped at 1 (light rain 420 gives 0.7); 0 on snow maps | 12 s | 90 s |
| rain | precipitation / 1024 as it is now (no filter); 0 on snow maps | at once | at once |
| snow | max(precipitation, dust) / 600, capped at 1, on snow maps only (a blizzard is snow too) | 25 s | 120 s |
| dust | dust level / 1024; 0 on snow maps | 15 s | 60 s |

Times are game seconds (time constants of an exponential approach, WEATHER_SURF_* in ion.cpp). The state is stepped by the number of game frames since the last call, so it holds still while the game is paused. A value below 0.002 with a zero target snaps to 0.

It is never saved. After a load, after the frame counter went back or jumped more than 10 s, or when the weather seed changed, it is rebuilt by running the same filter over the last 360 s in 2 s steps from the director's schedule (`Weather_Evaluate`, a pure function of the frame and the seed). So a game loaded in the middle of a storm shows wet ground at once.

Found and fixed before this run: `_SurfFrame` was used before its definition (the tree did not compile). It is now defined with the other grade state near ion.cpp line 612.

Not verified: the rebuild uses the schedule while the live step uses the director's PrecipLevel and DustLevel. If those differ (a gameplay ion storm suppresses dust in `Sim_Dust_Level`; the rebuild does not apply that), the dust film can be a little off for up to a minute after a load.

Who calls it: tactical.cpp `Gpu_Surface_Weather`, once per game frame, only on GPU-drawn Modern HD frames. With the view off it is never called.

## 2. Wet pavement

**Which cells count.** Decided per cell in the terrain pass's prepare (gputerrain.cpp), next to the water code, only on true-colour frames and while wet >= 0.01. A tile diamond is paved when:
- the tile's own land type is road (`IsometricTileTypeClass::Land_Type(subtile) == LAND_ROAD`; the tile's, not the cell's, because an overlay such as a bridge can replace the cell's land type), and it is not a dirt road piece (`CellClass::Is_Tile_Dirt_Road`: junctions, curves, straights; plus the eight DirtRoadSlopes tiles); or
- it belongs to the pavement sets whatever its land type says (`Is_Tile_Pavement`, `Is_Tile_Misc_Pavement`, when the theatre defines those sets).

So: every tile the artists classed as road except dirt roads (paved roads and, where so classed, their ends, slopes and medians), plus the pavement patches under bases. Dirt roads, clear ground, rough, sand, rock, beach, ice, rails, tunnels and water are not paved. Extra images (the raised parts of a tile) are never paved. Snow maps never get it (wet is 0 there). Non-paved ground keeps the existing V9 wet-ground grade only; the grade also still covers pavement.

**How it is carried.** The last float of a terrain instance (i_data2.w) already holds the water code (1 to 16). A paved diamond holds 32 there (`PAVE_CODE`). No vertex format change.

**Terrain pass (fs_gputerrain.sc, uniform u_pave[3]).** Per paved pixel:
- colour = saturate more (PAVE_SATURATE x wet), then darker (PAVE_DARKEN x wet);
- puddle patches: a slow pattern fixed to the map (world pixels, wave number PAVE_PUDDLE_SCALE); between patches the sheen keeps PAVE_FILM_MIN of itself;
- sky sheen: cool tint (0.80, 0.88, 1.0) x PAVE_SHEEN x wet x patch x the pavement's own lit brightness;
- falling rain: the sheen is raised evenly by PAVE_RAIN_SHEEN x rain, same scaling. There is no moving pattern on the pavement: the drops are the splash pass's (ion.cpp), fixed where they land. A sliding shimmer here was multiplied up inside light pools and showed as dots crawling through the light (removed in h22);
- writes the world alpha mark 5/255 (`PAVE_MARK`; water is 2/255).
Everything is multiplied by the pavement's lit brightness (map light level, fog and shroud darkness are already in the colour), so nothing glows in the dark or under shroud.

**Light pass (fs_worldlight.sc, uniform u_wlPave).** A pixel whose world alpha is the pavement mark and whose height is within 24 leptons of the ground (occluder map, the same test as water) reflects each WORLD or FLASH light (point, tower disc, headlight pool; not lamp flares): the light's colour x its weight there x PAVE_LIGHT x wet x (PAVE_LIGHT_BASE as an even sheen + the rest x PAVE_LIGHT_PATCH in the puddle patches of the terrain pass, same pattern and wave number, stronger by PAVE_LIGHT_RAIN in full rain). The reflection has no clock: earlier moving glints (a product of two sines sliding about 0.7 px per game frame) showed as a lattice of dots scrolling through every light on wet pavement (removed in h22; the average strength is unchanged). Structures over pavement are higher than the ground and take nothing; units carry their own mark. Needs the occluder map; without it there are no light reflections. The pavement mark is not read as a unit's coverage.

**Drying.** Everything scales with wet, which fades over 90 s after the rain stops; the rain sheen follows rain and stops with it.

## 3. Temporary weathering of vehicles and structures

**Who gets it.** tactical.cpp `Gpu_Weathering_Begin` / `_End` round the body draw of each vehicle and aircraft (Draw_Objects), each structure (Draw_Objects, Draw_Buildings) and each structure's attached pieces (Draw_Overlays: turrets and the like). Conditions: RTTI_UNIT, RTTI_AIRCRAFT or RTTI_BUILDING; `Cloak == UNCLOAKED`; `Visual_Character() == VISUAL_NORMAL`; at least one of wet, snow, dust >= 0.01. Not infantry, not animations or effects, not terrain objects, not the interface (interface records are skipped by the recorder).

**Stealth.** Three separate guards: the tactical test above; the sprite pass gives nothing to a record tagged for the stealth shader or belonging to a building's cloak group (gpusprite.cpp `Emit_Weathering`), which also covers a building fading in or out; objects the player is not shown are never drawn at all. A cloaked or cloaking object therefore never shows snow, wet or dust.

**How it is carried.** Each sprite record made meanwhile is flagged; at the bake a ninth parameter texel per sprite (DATA_TEXELS 8 -> 9) holds: on, the image's first row relative to the object's top, 1 / the object's height. The frame's state is copied at the bake, so a late present draws what was recorded. Only true-colour frames draw it.

**What "facing up" is.**
- Vehicles and aircraft drawn from their true-colour voxel twin: the per-pixel voxel normal already in the voxel page's alpha, dotted with world up in the voxel view's frame (`VoxelTc::View_Up`); smoothstep SNOW_UP_LO..SNOW_UP_HI.
- Everything else (structures, which are shapes or TC32 frames; shape-drawn vehicles such as walkers; voxels without a twin or normal): no per-pixel information exists in the sprite path (the building side and height shading of the light pass lives in the light shader, not here). A simple screen-row guess is used: how far up the object the pixel is (structures: `Get_Render_Rect` rows; vehicles: the image's own rows), smoothstep ROW_LO..ROW_HI, times ROW_SHARE so the guessed cover stays weaker than the measured one.

**Per pixel (fs_gpusprite.sc, uniform u_spriteWx[8]), opaque pixels only** (shadows and translucent parts are skipped):
- wet: saturate (WET_SATURATE), darken (WET_DARKEN), plus a cool sheen WET_SHEEN on what faces up, flickering by RAIN_SHIMMER in full rain;
- dust: mix toward the dust colour by dust x DUST_COVER x (DUST_SIDE on sides .. 1 facing up);
- snow: mix toward the snow colour by snow x SNOW_COVER x facing up, less SNOW_GRAIN x a per-pixel grain;
- house colour stays readable: on house-colour pixels (palette 16 to 31; TC32 accent or emissive) every film is reduced by HOUSE_KEEP;
- film brightness follows the scene: light level (1 by day, 1 - NIGHT_DIM at full night) x (0.55 + 0.45 x the pixel's own shading); the per-object light of the light pass is applied afterwards, so lights light the snow like the rest of the object.

Each film follows its state value, so it builds and fades with the times in section 1.

**Values (gputerrain.h `GpuSurfaceLook`, the only place they are set).**

| Value | Chosen | Meaning |
|---|---|---|
| MIN_STATE | 0.01 | a state below this draws nothing (no tile or sprite is tagged) |
| PAVE_CODE | 32 | terrain instance code of a paved diamond |
| PAVE_MARK | 5/255 | world alpha written on wet pavement |
| PAVE_DARKEN | 0.10 | darker at full wetness |
| PAVE_SATURATE | 0.18 | more saturated at full wetness |
| PAVE_SHEEN | 0.16 | sky sheen inside a puddle patch, times lit brightness |
| PAVE_FILM_MIN | 0.35 | share of the sheen kept between patches |
| PAVE_PUDDLE_SCALE | 0.045 | patch wave number, radians per world pixel (patches about 140 px) |
| PAVE_RAIN_SHEEN | 0.03 | extra even sheen at full rain, times lit brightness |
| PAVE_LIGHT | 0.55 | light reflection per unit of a light's weight at full wetness |
| PAVE_LIGHT_BASE | 0.35 | share of it that is an even sheen |
| PAVE_LIGHT_PATCH | 0.2 | the rest of the reflection, times this, inside puddle patches |
| PAVE_LIGHT_RAIN | 0.6 | patch reflection this much stronger in full rain |
| WET_DARKEN | 0.07 | wet vehicle or structure darker by |
| WET_SATURATE | 0.12 | and more saturated by |
| WET_SHEEN | 0.10 | sky sheen on parts facing up, times light level |
| RAIN_SHIMMER | 0.5 | sheen flicker share in full rain |
| SNOW_COVER | 0.55 | most of a pixel facing fully up that snow covers |
| SNOW_UP_LO / SNOW_UP_HI | 0.35 / 0.85 | normal . up where snow starts / is full |
| SNOW_GRAIN | 0.25 | per-pixel variation of the cover |
| DUST_COVER | 0.30 | most of a pixel a dust film covers |
| DUST_SIDE | 0.45 | share of it on parts not facing up |
| HOUSE_KEEP | 0.65 | share of every film removed on house colour |
| ROW_SHARE | 0.6 | screen-row guess: share of the cover it may reach |
| ROW_LO / ROW_HI | 0.45 / 1.0 | screen-row guess: height up the object where "facing up" starts / is full |
| NIGHT_DIM | 0.55 | films darker by this at full night |
| SNOW_R, G, B | 0.88, 0.92, 0.98 | snow colour at full light |
| DUST_R, G, B | 0.66, 0.55, 0.40 | dust colour at full light |

The state's own times and thresholds are the WEATHER_SURF_* constants in ion.cpp (section 1).

## 4. Fair-weather clouds (as found in the code, one fix)

Written by the interrupted session; its comments cite "weather_audit.md section 11", which does not exist (weather_audit.md ends at section 10 and was last written on 14 Nov). This section stands in for it.

- ion.cpp: `Render_Fair_Cloud_Shadow` = 0.11 (WEATHER_FAIR_STRENGTH) x (1 - smoothstep of cloud cover between 0.05 and 0.70) x (1 - 0.85 x night) x (1 - dust). So scattered patches in clear weather, giving way to the overcast layer (`Render_Cloud_Shadow`, up to 0.22) as cover rises, almost gone at night, gone in a dust storm. `Render_Fair_Cloud_Tile_Scale` = 1.25 (repeat 2000 ground px against the overcast layer's 1600). `Render_Fair_Cloud_Cover`: 14% of the ground under a patch's dark core, 30% touched by its soft edge.
- tactical.cpp (cloud hand-off): same wind and drift as the overcast layer, own repeat, offset (0.43, 0.19) so the patches do not sit on the overcast layer's; `Backend_Set_Fair_Clouds(uv, strength, core, edge)`.
- bgfxbackend.cpp: `Ensure_Fair_Cloud_Texture` builds a 256 x 256 texture from the same tileable noise, thresholded from the noise's own histogram so that exactly the core and edge shares are covered (smoothstep between); `Submit_Cloud_Overlay` draws it just before the overcast layer with the same multiply (dst x (1 - k x (1 - tex))), inside the same pieces, so dialogs are cut out and the interface layer, drawn after, is never shaded. The texture is rebuilt if the shares change and released at shutdown.

Read end to end and found coherent. One defect fixed: the cloud overlay is drawn at present time whether or not the GPU world view is on, so the patches also shaded the view-off picture in clear weather, which breaks the "view off is unchanged" rule. tactical.cpp now passes strength 0 unless `GpuTerrain_World_View_Active()`. Compare frames are not affected either way (the overlay is not part of what the compare reads).

Not checked on screen: whether 11% reads as cloud shadow or as dirt on the ground; whether the patch size suits 4K. Cost: one more full-view textured quad per present while the strength is above 0.004 (estimate under 0.05 ms at 4K); nothing otherwise.

## 5. What else the interrupted session changed (03:20 to 03:39), from code comments

- **Stealth on buildings** (comments cite "docs/gpu_water_stealth.md section 2.1"; that section was never written, the doc ends at section 3 with no 2.1). A cloaked or fading building is one stealth silhouette made of all its images. cloak.h / cloak.cpp `StealthEngineClass::Gpu_Building_Group_Begin` / `_End` (strength from TranslucencyLevel, `GpuCloakLook::BUILDING_STRENGTH`, `BUILDING_EDGE`); gpusprite.h / gpusprite.cpp `GpuSprite_Begin_Cloak_Group`, `_End_`, `_Suspend_` (up to 16 members per building); gpupost.h / gpupost.cpp `GpuPost_Fx_Scene_Cloak_Group`; shaders/fs_worldfx_scene.sc kind 4; building.cpp (the group round the building's draw; suspended while a vehicle is drawn through a factory door); anim.cpp (a building's own animations join its group); techno.cpp (a building's shape is not tagged per image when the group handles it). Read only as far as needed here: it builds, and the weathering above respects it. Not reviewed in depth.
- **blight.cpp line 108**: a light tower the player is not shown (`Visual_Character() == VISUAL_HIDDEN`) throws no pool and no beam, commented "2026-11-15, both paths". This also changes the view-off CPU picture, which the entry before it in dx12_gpu_plan.md had left alone on purpose ("needs the user's go-ahead"). It closes a stealth leak; left as found for the user to decide.
- **bgfxbackend.cpp / .h, tactical.cpp (03:36)**: the fair-weather clouds (section 4).
- **ion.cpp / ion.h (03:39)**: the fair-weather cloud functions and the surface state (section 1).
- **Generated shader headers (03:32)**: a full shader build.
- Other changes in techno.cpp and building.cpp from that window: not identified.

## 6. Cost (estimates, native 4K; nothing was measured)

- Dry, no snow, no dust: nothing. No tile or sprite is tagged, the shader branches are not taken. The only standing cost is the ninth sprite parameter texel: 12.5% more parameter data uploaded per frame (about 80 KB more at 5000 sprites) and a 2048 x 72 instead of 2048 x 64 float texture.
- Wet pavement, terrain pass: about six sines per paved pixel. A view with a few roads: under 0.05 ms. A fully paved city view (about 8M pixels): 0.15 to 0.3 ms.
- Wet pavement, light pass: two sines and a pow per wet pavement pixel in tiles that hold lights, one multiply per light there: under 0.05 ms.
- Weathering: one more parameter fetch and about 30 arithmetic operations per covered opaque pixel of vehicles and structures. A large base (1 to 2M such pixels): 0.05 to 0.15 ms. CPU: per drawn vehicle or structure a few compares and one cached state read; the state itself is evaluated once per game frame.
- Fair clouds: section 4.

## 7. Limits, and what remains

- Paved is per cell and follows the tile's land type. A tile classed road that is not pavement to the eye would glisten; a paved-looking tile classed clear would not (unless it is in the pavement sets).
- Things drawn over wet pavement without depth and without a unit mark (animations, debris, smoke at ground height) can take the light reflection, as over water. Units only carry their mark on frames with the light pass.
- Structures have no normals: the snow and the sheen are a top-weighted guess, not roofs. A tall wall facing the viewer gets dusted near its top. If it reads wrong, lower ROW_SHARE or raise ROW_LO.
- A structure's own animations (not drawn inside its Render) are not weathered, so an animated part can look cleaner than the body under snow or dust.
- Buildings remembered under fog (drawn by the fog layer) are not weathered.
- Shape-drawn vehicles and voxels without a true-colour twin use the image's own rows, which include empty canvas.
- Snow grain is in image pixels: on a turning voxel it changes with the frame.
- Both effects need a true-colour frame. If the GPU cannot hold the true-colour tables the view draws in parity and gets neither (the light pass then finds no pavement marks).
- Not done: snow lying on the ground or on pavement, puddle splashes tied to the rain particles, real reflections of objects in wet pavement, weathering of infantry and terrain objects (trees), a face map for structures.

## 8. Files, build

Touched by the scheduled run: code/gputerrain.h (GpuSurfaceLook, view fields), code/gputerrain.cpp, code/shaders/fs_gputerrain.sc, code/gpulight.h, code/gpulight.cpp, code/shaders/fs_worldlight.sc, code/gpusprite.h, code/gpusprite.cpp, code/shaders/fs_gpusprite.sc, code/tactical.cpp, the generated shader headers, this file, docs/dx12_gpu_plan.md.

Build ERRORS:0, no warnings in the touched files; shaders 63 outputs with --Werror; ctest 18 of 21 passed: netpacket failed (known, another session's network edits), gamedirs and wdtcontract did not run because their executables are not built (tests registered by other sessions since the last round). Nothing was launched, deployed or seen.

**To check in game.** Rain on a map with paved roads and a base on pavement, day and night, with lights near the road: is the sheen visible but not a mirror; do the puddle patches look like water or like a pattern; do light reflections stop at structures. A snow map in snowfall and a blizzard: do vehicles get white tops and keep their house colour; do structures look dusted or washed out. A dust storm: is the film visible. A stealth tank and a building under a stealth generator in each: nothing on them. View off in clear weather: no cloud patches.

## 9. Rain puddles in craters (2026-11-15, later; built, never run)

While it rains and while the ground is still wet afterwards, craters hold shallow puddles. GPU world view in Modern HD only; render-only. Nobody has seen it on screen.

**Which smudges.** Per cell, `CellClass::Smudge` and its `SmudgeTypeClass`: `IsCrater` types (CR1..CR6, CRATER01..12 in the stock rules) pool; `IsScorch` types (burn marks) only darken when wet; anything else nothing. Read for every cell the terrain pass walks each frame into the water field's alpha (255 crater, 100 scorch, 0 none; docs/gpu_water_stealth.md section 3.1), so new craters and removed smudges are picked up the frame they are drawn. A crater spread over several cells has every cell marked, so its puddle covers them together.

**Shape.** The crater field is bilinear over cells, 1 at a crater cell's centre and falling to 0 at its neighbours' centres; the puddle is where it, plus a fixed two-scale noise rim (about +-0.16), exceeds a threshold: PUDDLE_SIZE in full wetness, rising by PUDDLE_SHRINK as the ground dries, so puddles shrink toward the crater centres and vanish (`water_common.sh Wc_Puddle`, soft edge PUDDLE_EDGE). Organic outlines, no cell grid, not discs.

**When.** The wetness is `Render_Surface_State` wet (builds over 12 s, fades over 90 s; section 1). Below PUDDLE_MIN_WET there are no puddles. Snow maps and dust storms give no wetness, so nothing then; dry weather nothing.

**Drawn** by `fs_waterfx.sc` kind 0, stage 0 of `GpuTerrain_Submit_Water_Fx` (docs/gpu_water_stealth.md 3.6): in the presenter's world view after the scene effects and before the light pass, the grade, the soft shroud and the interface; over the bounding box of the crater and scorch cells in view only. Per pixel: the ground position from the world depth; skipped where the world alpha holds an object mark (anything above the water / wet-pavement marks), where the pixel stands 24 leptons or more above the occluder map (structures, anything upright), and under shroud (light buffer). Then:
- the puddle: darker by PUDDLE_DARKEN x wetness (a little more toward the deep middle), plus a cool sky sheen PUDDLE_SHEEN x wetness x the lit brightness of the picture under it, slowly shimmering;
- rain: drop rings (the water's own rings, `Wc_Rings`, same grid and rates) brighten the sheen where they pass while rain falls;
- around a puddle and under scorch marks: wet soil darker by SCORCH_DARKEN x wetness (no sheen).

**Lights.** The light pass (`fs_worldlight.sc`) finds the same puddle shape from the field (same function, same threshold) on unmarked ground pixels and reflects each WORLD or FLASH light there: PUDDLE_LIGHT x wetness as an even sheen over the puddle shape (no clocked glints; h22). Like wet pavement it needs the occluder map.

**Reuse.** The light reflection follows the wet-pavement reflection (same place in the light loop, max with the pavement term, so a crater on wet pavement is not lit twice); the sheen follows the pavement sheen (times lit brightness); the rings are the water's.

**Values (gputerrain.h GpuWaterLook).**

| Value | Chosen | Meaning |
|---|---|---|
| PUDDLE_DARKEN | 0.30 | wet centre darker by this at full wetness |
| PUDDLE_SHEEN | 0.20 | sky sheen at the centre, times lit brightness |
| PUDDLE_SIZE | 0.62 | threshold on the crater field in full wetness (higher: smaller puddles) |
| PUDDLE_SHRINK | 0.30 | threshold rises by this as the ground dries |
| PUDDLE_EDGE | 0.10 | soft edge width on the field |
| PUDDLE_LIGHT | 0.32 | light reflection per unit of a light's weight at full wetness (the old 0.7 x its average glint factor) |
| PUDDLE_MIN_WET | 0.15 | no puddle below this wetness |
| SCORCH_DARKEN | 0.10 | scorch marks and the soil round a puddle darker by this when wet |

Ring values: RING_* in docs/gpu_water_stealth.md 3.10.

**Cost (estimate).** Nothing when dry, on snow, in dust or with no crater or scorch mark in view. Otherwise the box round those cells: five texture reads and two noise evaluations per pixel, under 0.1 ms at 4K for a cratered battlefield; the light pass adds one texture read and two noise evaluations per unmarked pixel in tiles with lights while wet.

**Limits.** The puddle is centred on the crater's cell, not on its art. Units are excluded by their object mark, which the sprite pass writes only on frames with the light pass; puddles need the occluder map, which comes with it, so a frame without the light pass has no puddles. Flat things drawn at ground height without a mark (animations, debris, overlays) can take the darkening and sheen. Puddles do not reflect objects.
