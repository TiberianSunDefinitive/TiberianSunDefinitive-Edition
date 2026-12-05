# Weather audit: performance and visuals (2026-11-14)

Request: "Look at the way weather operates currently (including and excluding ion storms) try to address performance and vision." The user later said "vision" means visuals (how weather looks). Visibility of the battlefield is covered only where it is a visual defect.

Every claim below is tagged:
- **[measured]**: from the debug logs.
- **[read]**: verified by reading the code.
- **[assumed]**: an estimate or inference.

Nothing was run in game. No benchmark was run.

## 1. How weather works today

### Simulation side [read]

The weather director lives in `code\ion.cpp`. `IonStormClass::Weather_AI` runs once per logic tick, from `IonStormClass::AI` in `logic.cpp`.

**Weather chain.** Weather is a chain of systems: clear, overcast, light precipitation, heavy precipitation, ion and dust.
- Each system lasts 2 to 8 minutes.
- Types follow a Markov table keyed by a hash of the scenario name and the session seed. The game RNG is never touched.
- Successive systems cross-fade over 60 s.
- The director outputs `CloudLevel`, `PrecipLevel`, `IonLevel` and `DustLevel` (0..1024) and `CurrentWeather`.
- Snow theatre turns precipitation into snow and has no ion or dust. Under the Definitive rules outside the campaign and the tour it has ion storms as well when the lobby's "Ion storms" is on (see "Regular storms and the lobby's Ion storms").

**Day and night.**
- The clock is a pure function of `Frame`. The default day length is 45 game minutes in code; the comment says 20, which is stale. The start hour is 07:00-10:00, hashed from the map name.
- At full night a map authored at 90% ambient or brighter falls to 37% of it. Night carries a blue tint, and dawn and dusk a warm one.
- `Sim_Darkness` feeds the night accuracy penalty in `bullet.cpp`. This is simulation state and uses the sync RNG.

**Relight steps.** Lighting changes only every `WEATHER_STEP_FRAMES` (45 frames).
- Ambient walks at most 4 units per step. Tint deltas are quantised to 3 points.
- A tint change runs `LightSourceClass::Relight_Map`: `Init_Drawer` on every cell, which gathers all lights, re-picks a drawer and possibly builds a new `LightConvertClass`.
- An ambient-only change runs `Map.Update_Cell_Colors`, which calls `Recalc_Light` on every cell.
- Either one sets `GS_REDRAW_TACTICAL`, a full rebuild of the 4K tile cache.
- `Scen->CurrentAmbientLight`, `Scen->DesiredAmbientLight` and the `Scen` tints are saved and CRC'd. The director keeps them a pure function of `Frame`.

**Gameplay ion storms.** On Classic and CnCNet, and in the campaign and the tour, these only happen when the map sets `[SpecialFlags] IonStorms=yes` or a trigger starts one; an ion weather system without the flag is visual only there. Under the Definitive rules outside the campaign and the tour the lobby's "Ion storms" decides: on, every ion system is a gameplay storm; off, the cycle has a regular storm in its place (see "Regular storms and the lobby's Ion storms" below). The director raises them on the exact first frame of an ion system, after the `LightningDeferment` warning. Effects of an active storm:
- **Radar:** off for the player (`house.cpp:8072`).
- **Aircraft:** airborne aircraft crash at the start, and aircraft cannot fire (`aircraft.cpp:4269`). Factories land new aircraft (`building.cpp:4234`).
- **Ion-sensitive locomotors:** hover and jumpjet units are powered off (`Ion_Storm_Begin`, `foot.cpp:1494`, `hover.cpp:382`), and jumpjet infantry will not fly (`infantry.cpp:4326`).
- **Height lighting:** uses `IonLevelLight` and `IonGroundLight` (`cell.cpp` `Init_Light` / `Recalc_Light`).
- **Lightning:** a chance of `Rule->LightningFrequency` in 1000 per frame (sync RNG).
  - Targets are random cells, or technos weighted 2%, rising to 42% for powered lightning-rod buildings and 12% for powered rod units.
  - Damage is `LightningDamage` with `IonStormWarhead`. Ion-immune teams are skipped.
- **Stealth:** no stealth interaction exists in this tree; a search for `Is_Ion_Storm_Active` found no cloak or stealth use.
- **Save state:** `IsActive`, `StartFrame`, `Duration` and `Deferment` are saved. `Apply_Secondary_Effect` re-tints after a load.
- **Storm start and end:** `Apply_Tint` runs on every tile drawer and colour scheme, with screen static shown during the rebuild. `Retint_Object_Converters` and `Update_Cell_Colors` also run, and the theme music changes.

### Render side (never feeds back into the simulation) [read]

**`Weather_Render`** is called from `tactical.cpp` after the CPU glows and CombatFX, inside the tactical rectangle only. It does a raw lock of the composite, announced through `CompositeDirtyKnownLockScope` with exact marks, so it is not an untracked lock. It draws:
- rain and snow particles, rain splashes, and Tiberium spores;
- the lightning flash: a whole-view brighten for 300 ms of wall clock.

**GPU overlays:**
- Cloud shadows and dust haze: `Video_Set_Cloud_Overlay`, drawn by `Submit_Cloud_Overlay` in `bgfxbackend.cpp`.
- They are drawn on the 32-bit scene target, anchored to the world, and drift on game time with `Render_Wind`.
- Dialogs over the battlefield are cut out of them.

**Other render-only pieces:**
- `LightSourceClass::Update_Lighting_System` keeps float "smooth" ambient and tint values for the lighting bridge.
- `Night_Object_Brightness` keeps units at no less than 55% of authored ambient at night.

**With no storm and no precipitation, per frame:**
- `Weather_AI`: a few integer operations per tick, plus a relight every 45 frames whenever the day-night or weather target moved.
- Spores whenever any Tiberium is in view.
- The cloud overlay quad when cloud > 0.

### INI controls [read]

- **Scenario `[Weather]`:** `Type=Auto|None|Clear|Rain|Snow|IonStorm|Spores|DustStorm`, `Intensity=0..100` (default 60), `DayNight=yes`, `DayLength` (minutes, default 45), `StartHour`.
- **Scenario lighting:** `IonAmbient`, `IonRed/Green/BlueTint`, `IonLevel`, `IonGround`.
- **`rules.ini`:** `IonLightningFrequency`, `IonLightningRandomness`, `IonLightningDamage`, `IonStormDuration`, `IonStormWarning`, `IonStorms`, `IonStormWarhead`, `LightningSound` (commented out in rules), `WindDirection`, `NightAccuracyPenalty`, `NightScatterMax`.
- **`SUN.INI` and `modernization\ini`:** no weather keys found.

## 2. Measured costs

Units: BENCH values are TSC/16 ticks, about 262,500 per ms. `Benchmark::Value` is a running mean over the last ~256 calls, so it ramps rather than jumps. `relight`, `fullredraw` and `cfull` are counts per 128 sim frames. In these runs the game ran at about 500-600 sim frames per second, so a BENCH window is about 0.2-0.3 s.

### Full tactical rebuild [measured]

A relight costs one full tactical rebuild.
- First frame of a match: `[22:45:16.900] BENCH ... tactical=8495922 ... fullredraw=1` is about 32 ms.
- `[00:14:53.820] ... tactical=6943137 ... fullredraw=1` is about 26 ms.

### Relight hitches [measured]

**22:45 log.** Each window has relight 1-2 and fullredraw equal to relight. p99 is 4.4-8 ms in windows with no relight or one relight. With two relights p99 jumps to 50.20 and 54.24 ms:
- `[22:45:23.087] ... fullredraw=2 ... relight=2 ... p99ms=50.20`
- `[22:45:23.629] ... fullredraw=2 ... relight=2 ... p99ms=54.24`

With 128 samples, p99 is the second-worst frame, so it only shows a spike when two happen in one window. One relight is therefore a 20-55 ms frame on this PC.

**00:03 log.** Windows with relight 2-3 show p99 of 17-39 ms, against 6-8 ms without:
- `[00:10:33.454] r=2 p99=19.64`
- `[00:12:05.090] r=3 p99=34.49`

**All 13-14 Nov logs** (4395 windows with frames). Relights occurred in 1118 windows, about one relight every 70-110 sim frames during day-night and weather transitions. Mean `fullredraw` per window tracks `relight` (1.04, 2.03, 3.02), so almost every full redraw in normal play comes from the weather director. Only 70 windows had a full redraw without a relight.

### Weather render cost [measured]

- **Clear or light weather:** `weather=` stays at 80-4,400 ticks per call, which is 0.0003-0.017 ms.
- **Rain, 00:11:16-00:11:30:** about 4,100-4,400 ticks (about 0.016 ms).

**Ion storm, 00:10:38-00:10:51.** The `weather=` mean climbs to 280,597 ticks (about 1.07 ms per frame):

```
[00:10:46.633] weather=280597 ... cfull=128
```

The matching `cfull_cause` lines show full restore and upload on every frame, from `coverage` and `rect_overflow`:

```
[00:10:41.696] BENCH cfull_cause ... coverage=128
[00:10:48.895] BENCH cfull_cause ... rect_overflow=128
```

At about 550 sim frames per second, lightning at 10 in 1000 per frame is about 5 bolts and flashes per second. With each flash 300 ms long, the flash runs on almost every frame [assumed]. So most of that 1 ms is the whole-view flash pass, and the rest is the rain [assumed].

**At normal game speed** (60 frames per second at most) the same storm gives about 0.6 bolts per second, so the flash runs about 20% of the time [assumed].

### Costs found by reading the code [read]

- **Flash:**
  - Every frame of a flash runs a table lookup on every tactical pixel, about 7.8M at 3672x2128.
  - It marks the whole tactical rectangle dirty, which forces a full 15 MB restore and upload.
  - It recomputed the visible-terrain mask, which the flash never reads.
- **Rain and snow:**
  - At most 1800 particles of up to 10 pixels, plus 384 splashes: a few tens of thousands of blended pixels.
  - About 2 grid marks per particle.
  - The mask (about 31k cells) and the depth calibration are rebuilt every frame while scrolling, otherwise every 250 ms.
  - Heavy rain spread over the view pushes the dirty grid past its 40% coverage or rectangle cap. This forces full restore and upload (inherent while it draws on the CPU).
- **`Relight_Map`:**
  - Runs `Init_Drawer` on every cell.
  - `Gather_Cell_Light` over all enabled lights for each cell is SSE, so cost grows with cells × lights.
  - `Find_Or_Make_Drawer` was a linear search of `TileDrawers` per cell, so cost grew with cells × drawers.
  - Each new tint mints `LightConvertClass` tables. Each constructor runs `Apply_Tint`, which also invalidates the GPU drawer and sprite tables (gputerrain / gpusprite generation bump).
  - Old drawers are freed 8 per frame afterwards.
  - Cost grows with map size [read]; the absolute share is not measured, see the new `relightms` field.
- **`Update_Cell_Colors`:** a cheap per-cell integer pass. Its cost is in the full redraw it causes.
- **Allocations:**
  - `_Systems` vector growth is rare.
  - `Weather_Update_Mask` reuses the mask vector with `assign`, so no reallocation after the first frame.
  - There are no per-frame heap allocations in the weather render [read].

## 3. Fixes made (no look, simulation or save change intended)

1. **`isotype.cpp` `Find_Or_Make_Drawer`: 64-slot memo of tint to list index.**
   - An entry is trusted only while `TileDrawers[index]` is still that drawer with that tint, so it returns exactly what the search would.
   - Drawers are only created when no match exists, so there is at most one drawer per tint.
   - Turns the O(cells × drawers) part of every tint relight into O(cells).
   - Saves [assumed]: a few ms per tint relight on maps with many lit structures. Nothing for ambient-only relights.
2. **`ion.cpp` lightning flash: SSE2 arithmetic, 8 pixels at a time.**
   - Bit-for-bit the same as the old table: per channel `c + (((t - c) * k) >> 8)` with an arithmetic shift, black kept, table used for the row tails.
   - Saves [assumed]: about 2-4x on the flash pass. The full upload it forces is unchanged.
3. **`ion.cpp`: visible-terrain mask rebuilt only when drops are drawn.** The flash never used it. Saves [assumed]: about 31k cell lookups per frame while scrolling during flash-only frames.
4. **`ion.cpp` and `gscreen.cpp`: new BENCH field `relightms`.**
   - Worst time in the window of the director's map-wide relight pass (`Relight_Map` or `Update_Cell_Colors`), in ms.
   - It does not include the full redraw it flags; that is in `tactical` and `shroud`.
   - The next run will show how much of the 20-55 ms hitch is the map pass and how much is the 26-32 ms 4K rebuild.

**Not changed:**
- **Relight frequency.** Spreading, skipping or merging steps changes when and how lighting moves on screen; see options D1 and D2.
- **The simulation director.** Checksummed and saved state is untouched. The memo returns the same drawer as before, and drawers are render state.

## 4. Visual defects fixed

1. **Rain and snow vanished whenever Tiberium was in view.**
   - Spores rise from any visible Tiberium in every weather, and `Weather_Render` had `drops = PrecipLevel > 40 && !spores`.
   - So scrolling over a field switched the precipitation off, and it came back when the field left the view. It also stayed off for up to 4 s while the last spores died.
   - Now precipitation draws whenever `PrecipLevel > 40`. Spore weather still has no precipitation.
2. **Snow flakes turned dark on dark ground.**
   - Single-pixel flakes blend at "alpha 120" on a percent scale. The background weight went negative and the 8-bit result wrapped.
   - On any pixel darker than about 69% grey (rock, roads, shadow, night), the white flake (242,247,255) came out as a dark blue-grey speck, about (34,40,50) on black.
   - `Weather_Blend_Pixel` now clamps alpha to 0..100, so the flake is fully covering as intended. On bright snow it was already about full cover, so the snow-ground look barely changes.

**Checked and found correct [read]:**
- **Movement is time-based.** Particles, splashes and spores move by wall-clock dt, clamped to 0.1 s, so speed does not depend on frame rate. Spawn counts are per frame but fixed, not per second.
- **Clipping:**
  - CPU weather is clipped to the tactical rectangle, so it never draws on the sidebar, the top bar or later dialogs.
  - The GPU clouds and dust cut out dialogs.
  - Rain is clipped to explored, in-map 16x16 tiles.
  - Spores check `In_Local_Radar` and `IsMapped`.
- **World anchoring:** rain, snow, splashes, spores, clouds and dust stay fixed to the world while scrolling. Drops are depth-tested against terrain and buildings.
- **Flash:** decays on the wall clock, so pausing does not hold the screen white.

## 5. How each weather type looks now [read]

All CPU weather is drawn into the 565 composite before the GPU glows, haze, light, cloud and shroud overlays. It does not appear in the experimental GPU world view.

- **Clear.** No particles.
  - Day-night lighting steps every 45 frames, 3 s at 15 frames per second.
  - Night: down to 37% brightness on bright maps, moonlight blue (R -20, G -10, B +20 points).
  - Dawn and dusk: warm (R +18, G +4, B -16). Units never drop below 55% at night.
- **Overcast.** GPU cloud shadows.
  - A tileable noise texture multiplied over the view. Strength is 0.22 × cloud, and the texture keeps a 20% transmission floor, so the darkest patch is about 18% darker.
  - Drifts downwind at about 6 ground px per game second.
  - Ambient drops up to 14%.
- **Light rain** (precipitation 420 × 62-100%) **and heavy rain** (1024 × 62-100%): about 460-740 and 1100-1800 drops across the whole 3672x2128 view.
  - **Drops:** streaks 6-10 px long and 1 px wide, at a fixed slant of 1 across per 4 down (to the right, whatever the wind).
  - **Fade:** 70% opacity at the head down to 35% at the tail.
  - **Colour:** bluish grey (155,172,205), constant day and night, so drops read brighter than the ground at night.
  - **Fall speed:** about 520-700 screen px/s.
  - **Splashes:** a 1 px dot at 75% for 60 ms, then a 3-pixel crown at 50/42% until 160 ms.
  - **Thunderstorms:** heavy rain with cloud over 90% gives screen flashes (see Ion storm) and thunder sounds.
  - **At 4K** the drops are thin, sparse and low-contrast. They read as faint scratches, and heavy rain is subtle.
- **Snow.**
  - **Flakes:** 1 px (75% of flakes, now fully opaque) or 2x2 px at 95% opacity, colour (242,247,255).
  - **Fall:** 35-75 px/s with ±3 px sideways sway.
  - **Settling:** a flake lies 0.5-1.2 s on the ground or roof, fading.
  - **At 4K** single-pixel flakes are very small.
  - No lightning on snow maps.
- **Ion storm.** World tint from the scenario `IonRed/Green/BlueTint` through every drawer, and ambient from `IonAmbient`.
  - **Rain:** at least precipitation 480 (about 840 drops), shifted toward violet (140,122,205).
  - **Lightning:** each bolt makes a jagged white laser trail into the sky, an explosion animation, and a whole-view flash.
    - Flash peak strength 820 gives level 12, about 44% of the way to blue-white, on every non-black pixel.
    - It fades quadratically over 300 ms in 16 brightness steps.
  - **Atmospheric flashes:** 520-920 strength.
  - **Start and end:** screen static frames are shown while drawer tables are rebuilt.
- **Dust storm** (GPU).
  - A warm multiply of up to R -1.5%, G -12%, B -30%.
  - An ochre veil (0.80, 0.66, 0.46) alpha-blended at up to 42% × the drifting bank density (25-100%).
  - Banks drift at 70 ground px/s, stretched along the wind.
  - Ambient drops up to 9%.
  - This is the weather that hides the battlefield most.
- **Tiberium spores.** Present in every weather whenever Tiberium is in view.
  - Up to 450 at once, spawning about 0.35 per visible Tiberium cell per second.
  - 3x3 additive points: green (Riparius), cyan (blue Tiberium), red (Cruentus).
  - They rise slowly, twinkle, and live 2-4 s.
  - On the 565 composite they are small at 4K.

**Banding and shimmer:**
- All CPU weather blends in 565, so faint drops quantise (5-6 bits per channel).
- The flash fades in 16 discrete levels.
- Clouds and dust are on the 32-bit target and are smooth.

**Pause:** rain, snow and spores keep moving while the game is paused, using the wall clock. Clouds and dust freeze, using game time.

**Shroud edge:**
- The rain mask works in 16 px blocks, so rain stops in a 16 px stair-step at the shroud boundary; the soft shroud mostly covers it.
- The flash brightens terrain under the shroud overlay before the overlay is applied.

## 6. Options awaiting the user's choice (visual design: not done)

| # | Option | What changes on screen | Effort | Risk |
|---|---|---|---|---|
| V1 | **Rain, snow, splashes and spores on the GPU post layer** (instanced quads on the 32-bit scene target, fed from the existing particle arrays) | Soft, anti-aliased streaks and round flakes with real alpha, no 565 banding. Weather appears in the GPU world view too. Removes the CPU lock and the dirty marks, so heavy rain no longer forces a full restore and upload. Occlusion behind buildings needs the CPU depth buffer uploaded or GPU world depth; at first drops might show in front of buildings | M-L | M |
| V2 | **Lightning flash on the GPU** (alpha-blend quad toward blue-white, same curve) | Removes the 7.8M-pixel CPU pass and the forced full upload per flash frame. Differences: GPU glows get brightened too, and black margins would lift slightly unless masked | S-M | L-M |
| V3 | **Rain look at 4K** | Scale drop count to the view area, 2 px or soft streaks, longer streaks in heavy rain, slant from `Render_Wind`/`WindDirection` (fixed today), drop colour following ambient so night rain is not brighter than the ground | S (CPU) or with V1 | L |
| V4 | **Snow look at 4K** | Larger soft flakes, wind drift, slower and varied fall, optional light ground whitening during heavy snow (GPU) | S-M | L |
| V5 | **Flash design** | Lower the whole-view brighten, or light only a radius around the strike plus a gentle global lift. Atmospheric flashes could light cloud undersides (cloud texture) instead of the whole view | S | L |
| V6 | **Ion storm grade on the GPU** | Replace the drawer-table re-tint and screen static with a GPU colour grade plus optional ion cloud and aurora layer. No stall or static at start and end | M | M (fog and sprite colour interplay) |
| V7 | **Day-night and weather ambient as a GPU grade** instead of baked cell relights | Smooth continuous dawn and dusk instead of 3 s steps. Removes the 20-55 ms relight hitch (full 4K rebuild) entirely. Lighting is graded in 32-bit. Changes how night looks (multiply after shading rather than through the drawer tables) | L | M-H |
| V8 | **Pause behaviour** | Rain, snow and spores freeze with the game, as clouds already do | S | L |
| V9 | **Wet ground** | Darken and slightly saturate terrain during heavy rain, puddle sparkle and splash rings (GPU) | M | L |
| V10 | **Spores** | Larger soft 32-bit motes (with V1), density options, or spores only in spore weather or near mature fields | S | L |
| V11 | **Dust storm readability** | Cap veil alpha lower near units, or add sand streak particles instead of a heavier veil | S | L |
| V12 | **Shroud edge for rain** | Clip rain per pixel against the soft shroud mask instead of 16 px blocks | S (with V1) | L |

**Performance options that change timing or look slightly:**

| # | Option | What changes | Effort | Risk |
|---|---|---|---|---|
| D1 | **Spread the full tile-cache rebuild** after a relight over 4-8 frames (`DirtyAreas` bands) | Removes the single 26-32 ms frame. For a few frames part of the view is one 4% step behind | M | M (isometric band seams) |
| D2 | **Skip relight steps that move ambient by 1 unit** (a 1% brightness change) or merge tint and ambient steps | About half as many relights during slow transitions; slightly coarser steps | S | L (sim result unchanged only if it stays render-side; ambient is CRC'd, so it must stay a pure function of Frame) |

## 7. Files changed

- `code\ion.cpp`:
  - Include `emmintrin.h`.
  - `Weather_Perf_RelightMaxUs`.
  - Snow alpha clamp in `Weather_Blend_Pixel`.
  - Drops no longer gated on spores.
  - Mask only for drops.
  - SSE2 flash.
  - Timed relight block.
- `code\isotype.cpp`: drawer memo in `Find_Or_Make_Drawer`.
- `code\gscreen.cpp`: BENCH `relightms` field.

Build: `build_locked.ps1` gave ERRORS:0 on 2026-11-14. Not run in game, not deployed, not committed.

## 8. Implementation status (2026-11-14, "address all honestly")

Nothing below was run in game or seen on screen; it is verified by reading and by the build only.

| # | Status | What the user will see |
|---|---|---|
| V1 | done | Rain, snow, splashes and spores are drawn on the 32-bit scene target (gpupost.cpp, shader fs_weather.sc) after the clouds and before the soft shroud, world-anchored, cut around dialogs, also over the GPU world view. No composite lock, dirty mark or forced upload on that path. CPU Weather_Render stays the fallback when the GPU post layer is unavailable or frame checksums are on. |
| V8 | done | Rain, snow, splashes and spores stop when game time stops (within 0.25 s), like the clouds. They still move by the wall clock while the game runs. The flash keeps the wall clock. Applies to the CPU fallback too. |
| V3 | done (GPU) | See look values below. CPU fallback keeps the old rain look. |
| V4 | done (GPU) | See look values below. |
| V10 | done | Soft additive motes with a faint halo (GPU); spawn rate 0.35 -> 0.28 per visible Tiberium cell per second (both paths). |
| V12 | done (GPU) | Drops are culled per landing cell (In_Local_Radar and not shrouded) instead of 16 px tiles; the soft shroud overlay drawn after the weather clips every primitive per pixel at the explored edge and the map border. Without the soft shroud only the per-cell cull applies. |
| V2 | done | Flash drawn on the GPU as dst * (1 + gain): no CPU pass, no forced upload, black stays black, unexplored ground is not lit (drawn before the shroud). |
| V5 | done | Peak about two thirds of the old one, softer envelope, brighter near a strike. CPU fallback flash also cut to two thirds (k up to 100/256 instead of 150/256). |

### Look values chosen (GPU path; all in ion.cpp, constants WEATHER_*)

- Rain: up to 3600 drops at full precipitation in a 3672x2128 view (scaled by view area and by precipitation; light rain about 900-1500). Streak base length 16-24 px times 0.85 (light) to 1.35 (heavy), so about 14-32 px. Half width 0.60 px (light) to 0.85 px (heavy), anti-aliased. Head opacity 0.42 (light) to 0.58 (heavy), fading to 0 at the tail. Fall 560-760 px/s. Slant = wind's screen x times 0.16 (light) to 0.30 (heavy) px across per px down, from Render_Wind (default east wind: 0.14-0.27, to the right). Colour (172,186,212) times (0.30 + 0.70 x ambient), so about 56% at full night; ion storms shift it by (-25,-55,0) toward violet.
- Splashes: a 1.1 px dot at 0.55 for 50 ms, then a 2:1 ring growing 1.8 -> 4.5 px, opacity 0.45 -> 0, gone at 240 ms; colour (200,212,232) times the same night factor.
- Snow: up to 2600 flakes (same scaling). Radii 1.3 px (60%), 2.0 px (30%), 2.8 px (10%), soft edge, opacity 0.90, colour (242,247,255) times (0.55 + 0.45 x ambient). Fall 40-90 px/s, drift 0.55 px downwind per px fallen, sway +-5 px. Settled flakes fade over 0.5-1.2 s as before.
- Spores: additive mote radius 3 px at 0.60 plus a 7 px halo at 0.10; species colours unchanged (green 130,240,130; cyan 15,180,255; red 255,60,50); fade, twinkle and life unchanged.
- Flash: gain at the strike 0.40 x strength (bolt 820: 0.32), away from the strike 35% of that (0.11), falloff exp(-2.2 r^2) over a 1100 px 2:1 ellipse; atmospheric flashes 0.40 x strength everywhere (0.20-0.36). Colour weights (0.90, 0.95, 1.0). Envelope: 35 ms rise, then (1-u)^2 over 420 ms. For comparison the old flash was a lerp toward blue-white of up to 44% (bolt) / 30-53% (atmospheric), about a 0.49 gain on mid-grey.

### Items 5-7

| # | Status | What the user will see |
|---|---|---|
| V6 | done | When the GPU weather layer is available and checksums are off, a gameplay ion storm no longer re-tints every drawer and colour scheme: no screen static and no stall at start or end. Its colour is a GPU grade (per channel IonTint / normal tint, the ratio the CPU re-tint applied) that eases in and out with a time constant of about one game second. The decision is made when the storm starts or is restored after a load (`_IonTintOnGpu`) and kept to its end; lightcon.cpp only bakes the ion tint into new converters when the CPU path is in use (`IonStormClass::Ion_Tint_In_Drawers`). Still a one-frame full redraw at start and end: the storm changes the cells' height lighting (IonLevel/IonGround) and the ambient target, which are cell lighting and therefore saved state. |
| V7 | partial | The day-night and weather ambient and tint glide on screen instead of stepping every 3 s (wave 1400, sky-1303): the screen shows them through `DayGlide::Glide` (dayglide.h), which on each change crosses from the value shown to the new one at an even rate over the 45-frame relight interval, on `Frame + RenderInterp::Alpha()` (stands still while paused), so consecutive steps join into one ramp; a sudden change (trigger, storm, load into a storm) is spread over the same time. The grade is the affine ratio (10 x shown + offset) / (10 x baked + offset), where the offset is the mean over a 8 x 6 grid of cells in view of height x LevelLight - GroundLight + the cell's local light (CellClass::Init_Light is affine in the ambient); the plain ratio over-brightened every step by about 0.75 % (measured). Night headroom and particle shading read the glided ambient (`Weather_Shown_Ambient`). The relight itself stays: CellClass::Brightness, TileBrightness, AltBrightness, Intensity and the cell tints are serialized in cell.cpp (CellClass::Serialize), so baking the cells at a frozen reference and grading the rest would change what saves contain. Cells whose height or local lights differ from the view's mean are still off by their share for the frames after a step. The CPU fallback keeps the plain steps. |
| D2 | done (GPU path) | One-unit ambient steps still update every cell (Update_Cell_Colors, exact), but do not flag the 4K tile-cache rebuild while the GPU grade is drawn; the grade carries the 1% on cached tiles and the next step redraws. Halves full rebuilds in slow dawn/dusk. Tint steps (Relight_Map) are not merged: a 3-point tint step on mixed fresh and cached tiles would show. |
| D1 | not done | Spreading the full rebuild over frames needs changes inside Tactical::Render's redraw scheduling (not the hook lines), and partly rebuilt bands would sit one step apart in a way a single full-view grade cannot correct. Left for a dedicated change with an in-game check. |
| V9 | done (GPU) | In heavy rain (precipitation above 500/1024, full at 900) the world grade darkens red 12%, green 10%, blue 5%, building up over about 15 s of game time and drying over about 40 s; one splash in four also throws a brief additive glint (1.4 x 1.0 px, up to 0.45). No saturation boost (a per-channel multiply cannot raise saturation). |
| V11 | done | Dust veil cap 0.42 -> 0.28 (bgfxbackend.cpp, applies whenever the dust overlay draws), plus up to 1400 wind-blown sand streaks (GPU layer) near the ground: 20-48 px, half width 0.6 px, opacity 0.30 x dust x sin(age/life), speed 1500-2400 leptons/s downwind, life 0.6-1.4 s, colour (205,172,122) times (0.35 + 0.65 x ambient). The warm dust multiply is unchanged. On the CPU fallback (checksums on) there are no sand streaks. |

### What still relights, and why

- Every director relight step still runs Relight_Map (tint steps) or Update_Cell_Colors (ambient steps): cell lighting is saved state.
- Tint steps and ambient steps of 2 or more units still flag the full 4K tile-cache rebuild (the 20-55 ms frame). One-unit ambient steps no longer do (D2, GPU path only).
- Ion storm start and end: one Update_Cell_Colors and one full rebuild each (height lighting and ambient), but no drawer re-tint, no static, no stall (GPU path).

### Known differences of the GPU path (by reading)

- The grade and the ion colour multiply everything in the tactical view drawn on the composite before the glows, including CPU-drawn health bars, text and CombatFX tracers; the CPU re-tint left those alone.
- Under the GPU ion grade, cells with coloured local lights keep their light's colour (the CPU re-tint replaced the whole drawer tint with the ion tint).
- Streak occlusion behind buildings is tested at five points per drop against the CPU depth buffer, not per pixel.
- Without the soft shroud overlay, weather is clipped only per landing cell.

### Files changed (this pass)

code/ion.cpp, code/ion.h (one declaration), code/gpupost.cpp/.h, code/bgfxbackend.cpp/.h, code/video.cpp/.h, code/lightcon.cpp (one condition), code/shaders/fs_weather.sc (new), code/CMakeLists.txt (shader job), modernization/tools/build_shaders.ps1 (shader list). tactical.cpp and gscreen.cpp unchanged (Weather_Render keeps its call and signature).

Build: shaders compiled (36 outputs), build_locked.ps1 ERRORS:0 after every item. Not run, not deployed, not committed.


## 9. Interface untouched by the grade; dust storms meet what is in their way (2026-11-14)

The user's feedback on section 8:
1. "Health bars, text, GUI and tracers should never be affected by "the grade""
2. "Dust storms should have effect on things in its way (particles or something)."

Nothing below was run in game or seen on screen. Everything is by reading and by the build.

### 9.1 What "the grade" covers

Every full-view weather colour operation: the ion-storm grade, the day-night/ambient glide grade, wet-ground darkening (these three are the one multiply in `GpuPost_Submit_Grade`), the cloud shadows and the dust storm's warm cast and veil (`Submit_Cloud_Overlay`), and the lightning flash (in `GpuPost_Submit_Weather`). The rain, snow, spores and sand particles are drawn in the same block, so they now also sit under the interface.

### 9.2 New order on the 32-bit scene target (bgfxbackend.cpp `Backend_Submit_Present`)

| view | what |
|---|---|
| VIEW_SCENE_UPLOAD (0) | CPU frame |
| VIEW_LIGHT, VIEW_WORLD, VIEW_OBJECTS (1-3) | GPU world view passes (world target; world sprites and ground glows) |
| VIEW_UI_SPRITES (4, new) | GPU world view: interface sprite layer (own transparent target, tactical size) |
| VIEW_WORLD_SHOW (5) | world target over the tactical view (world view only), then the grade, then the ground light overlay, clouds and dust, then rain/snow/spores/sand/dust particles and the flash (moved here from VIEW_POST_OVERLAYS) |
| VIEW_POST_HAZE, VIEW_POST (6, 7) | Tiberium haze, transient glows (unchanged, now after every weather operation) |
| VIEW_POST_OVERLAYS (8) | compare capture; then the interface: normal path = restore pass, world view = interface sprite layer, GPU overlay lines/quads, keyed CPU overlay (moved here from VIEW_WORLD_SHOW); then the soft shroud (still last) |
| VIEW_PRESCALE, VIEW_PRESENT (9, 10) | unchanged |

Consequences by reading: the ground light overlay is still under the clouds and dust (it was before); the transient glows and the haze are no longer shaded by clouds, the dust veil or the flash (they read as light); rain now falls under the glows. The GpuCompare capture now contains the clouds and weather (it held the grade before); compare frames are a debug tool for clear weather.

### 9.3 How the exclusion works

**Normal display path (CPU composite shown).** The interface is baked into the composite, so it needs a per-pixel mask. Interface draws are wrapped in *interface scopes* (video.h `Video_Ui_Scope_Open/Close`, `VideoUiScope`) that first name the composite pixels they may touch (`Video_Ui_Scope_Rect`, `Video_Ui_Scope_Line`). The composite is cut into 32 x 32 tiles; a named tile keeps three small buffers:
- *Before*: the composite when the scope opened.
- *Ref*: the composite when the last scope that named it closed.
- *Mask*: its interface pixels.

Opening a scope on a tile first clears from Mask every pixel that changed since Ref (the world was drawn over it), then copies Before. Closing marks every pixel that changed since Before and takes Ref. At present (`Ui_Send_Mask`, video.cpp) the pixels changed since Ref are cleared once more. So **a pixel is interface exactly when the last write to it came from inside a scope**, whatever world drawing happened in between, and **draw order is unchanged** (a unit drawn after another's health bar still covers it, and that covered part is graded like the unit).

The mask tiles go to an R8 texture of the frame's size (`Backend_Set_Ui_Mask`, one texture update per band of tile rows). After the glows, `GpuPost_Submit_Ui_Restore` (new shader `fs_uirestore.sc`) draws the frame texture's own pixel wherever the mask is set and discards elsewhere. The restored pixel is exactly what the CPU drew: no grade, cloud, dust, rain, flash, glow or haze. The soft shroud still goes over it, as before.

Failure direction: a pixel a scope draws outside what it named stays graded. The world is never left ungraded, because a pixel is only restored if a scope changed it and nothing outside a scope changed it afterwards. The one exception is a translucent or anti-aliased interface pixel (order line fringe, tracer glow halo): it is restored with the ungraded world mixed into it.

Cost:
- Nothing when no scope names anything.
- Otherwise, per named tile: a 2 KB copy and a compare at open, a compare and a 2 KB copy at close, and a compare at present. Objects are named only when they draw a decoration (selected, under the mouse, speaking, or allied with an insignia, a medic cross, a wounded soldier's bar, or a friendly vehicle or aircraft below 95 percent strength), not for every object in view.
- At most 2048 tiles (a quarter of a 4K view; about 10.5 MB of slot memory, allocated as used). Past that a name is ignored and that part stays graded.
- Upload: 1 KB of mask per interface tile. Draw: one quad per tile.
- Off in the GPU world view, on the CPU fallback (no GPU weather, or frame checksums on), and on presents of the visible surface (screen shake, zoom, dialogs), where the mask would not line up. The interface is graded on those presents.

**GPU world view.** The same scopes set `GpuSprite_Ui_Depth`. Sprite records made inside a scope (health bars, pips, selection bracket shapes, talk bubbles, insignia, waypoint cursors) are emitted after every world record, behind a separator batch. They are drawn into `VIEW_UI_SPRITES`, a transparent BGRA8 target of the tactical view's size with no depth: premultiplied, with the alpha written as coverage. A new frame without interface still clears the target; a present without a new frame keeps it. The backend lays the target over the scene after the weather and glows (`Submit_World_Interface`). Then come the GPU overlay primitives (order lines, LaserDraw beams, translucent fills) and the keyed CPU overlay (text, markers, rubber band, pip fills), moved from before the grade to after it. A compared frame keeps the interface records in the world target, in draw order, as the CPU reference has them.

### 9.4 Per-item table

"Free" means none of: grade, clouds, dust cast and veil, rain/snow/spores/sand/dust particles, flash. The soft shroud still applies to everything in the tactical view, as before.

| item | normal path | GPU world view | scope / name placed in |
|---|---|---|---|
| unit health bars, pips, group numbers, selection brackets (front), talk bubble, insignia, medic cross | free | free (sprite layer; brackets are CPU overlay lines) | tactical.cpp `Draw_Objects` around `Draw_Post_Render`, named by `Ui_Scope_Object` |
| building health bar, pips, front and rear selection brackets | free (rear bracket pixels the building body later covers show the body, graded) | free | tactical.cpp `Draw_Render_Hooks` |
| waypoint cursors, numbers, lines (both passes) | free (objects drawn later still cover the first pass) | free | tactical.cpp scope around both passes; named in `Draw_Waypoints` |
| rally lines (both passes) | free | free (CPU overlay) | named in `Draw_Rally_Points` |
| placement cursor (both passes), wall/fence/firestorm run previews | free | free | named in `Draw_Placement` (per cell; a 1200 x 720 box round the cursor for run previews) |
| rubber band | free | free (CPU overlay) | tactical.cpp, its four edges |
| radial indicators (sensor array, cloak generator) | free | free (CPU overlay) | building.cpp `Draw_Radial_Indicator`, its ellipse box |
| order (action) lines and their end markers | free (anti-aliased fringe pixels carry ungraded world) | free (GPU lines and CPU overlay, after the weather) | actionline.cpp `Draw_Action_Line_Segment`, the line with 8 px padding |
| LaserDraw beams (all detail levels) | free | free (GPU additive line, or CPU overlay at detail 0) | laser.cpp `Draw_It`, the beam with 6 px padding |
| CombatFX bullet tracers, missile exhaust glows, lobbed-shell cores | free | not drawn at all in the world view (CombatFX is left out there, as before this change) | combatfx.cpp scope around `Fx_Draw_Projectiles`, a box round each head |
| screen text, visual-mode banner | free | free (CPU overlay) | tactical.cpp scope after the unlock |
| Session.Messages (lines and edit field) | free within the named box (Width or 1024 px, whichever is wider, by MaxMessages + 2 lines) | free | gscreen.cpp scope; named in msglist.cpp `Draw` |
| tooltips over the battlefield | free | free | gscreen.cpp scope; named in cctooltip.cpp `Draw` |
| gadget buttons drawn into the composite | free (each gadget's rectangle) | free | gscreen.cpp |
| cursor | free: it is the Windows cursor (wincursor.cpp `SetCursor`), never in the frame | free | none needed |
| sidebar, tab strip, anything outside the tactical view | free: every grade and overlay is clipped to the tactical rectangle (already so) | free | none needed |
| dialogs over the battlefield | free: cut out of every overlay by the exclusion rectangles (already so) | free | none needed |
| transient GPU glows (muzzle and explosion lights, firestorm and laser fence glows, sonic wave glows, dynamic lights) | free: drawn after every weather operation (still under the shroud) | free | bgfxbackend.cpp order |
| Tiberium haze | free (moved with the glows) | free | bgfxbackend.cpp order |
| CombatFX impact sparks, impact flashes, water drops, rings, dust, smoke | graded (world: debris and smoke in the scene) | not drawn (as before) | decided: world |
| ground lights (structure and vehicle lights) | graded (world lighting; the grade, clouds and dust shade them as before) | graded | decided: world |
| building search-light beams (blight.cpp glow lines), sonic and laser waves, ion blast | graded (world effects) | as before (mostly left out of the world view) | decided: world |
| spotlights (Classic mode) | graded | not drawn (as before) | decided: world |

Not covered, and why:
- Presents of the visible surface (screen shake, zoom, a dialog presenting): the interface is graded on those frames because the mask would not line up with a shifted or scaled picture.
- An interface draw that spills outside what its scope named (a message longer than the named box, a tooltip or button drawn somewhere other than its rectangle) is graded there.
- More than 2048 named tiles in one frame (a quarter of the view): the rest is graded.
- In the GPU world view, CombatFX tracers are not drawn at all (pre-existing gap of slice 2).

### 9.5 Dust storms meet what is in their way (Task 2)

**Where.** All in ion.cpp, in the GPU weather layer, so they show in both display paths. Render-only: own random numbers (`Weather_Render_Random`) and map reads only. Nothing spawns or moves while the game is paused (dt is 0 after a quarter second without game time, as for the rain).

**Visibility.**
- An emitter must be in the playable map, not shrouded, and not fogged (`Dust_Emitter_Clear`; for a building its `IsFogged`).
- Cloaked or hidden objects do not emit (`Visual_Character() == VISUAL_HIDDEN`).
- Every particle is dropped while it is over a shrouded cell, and the soft shroud still clips per pixel.
- Puffs are depth tested against the CPU depth buffer like the drops. In the GPU world view that buffer holds no sprites, so they are not hidden there.

**What it does.**
1. **Streams climb and split.** Each sand streak and debris mote looks one cell downwind. A roof or rise there lifts it quickly, so it climbs the windward face before reaching it, and behind the obstacle it settles back slowly. While the step ahead is 1.5 levels or more, it is pushed across the wind to its side, so streams part around a building. Its opacity drops the higher it rides above the ground under it: the lee is calmer.
2. **Debris motes.** Small dark grains tumble downwind in hops along the ground.
3. **Windward puffs on buildings.** Soft sandy puffs rise up the upwind face of every visible building, top the roof, and are carried over it, growing and fading.
4. **Vehicles.**
   - A moving vehicle streams thin grit streaks off its downwind half and kicks up small ground puffs, both scaled by its speed (measured from its position change per game frame).
   - A standing vehicle gives off only a faint wisp on its windward side. Thin and faint, so units stay readable.
5. **Trees and Tiberium.**
   - Trees (flammable terrain objects) shed fluttering leaves from the crown.
   - Visible Tiberium cells (the spore sources) shed additive crystal glints in their species colour, carried off fast and low.

**Look values (ion.cpp constants; rates are per second at a full storm and scale with dust strength).**

| constant | value | meaning |
|---|---|---|
| WEATHER_SAND_LOOKAHEAD | 256 leptons | stream looks one cell downwind |
| WEATHER_SAND_RISE_RATE | 9 /s | climb toward the obstacle ahead |
| WEATHER_SAND_FALL_RATE | 2.2 /s | settle back in the lee |
| WEATHER_SAND_LIFT_SHARE | 0.85 | share of the step ahead climbed before reaching it |
| WEATHER_SAND_SPLIT | 0.45 | crosswind speed share while blocked |
| WEATHER_SAND_CROSS_DECAY | 3 /s | crosswind push fades once clear |
| WEATHER_SAND_BLOCK_STEP | 1.5 levels | step ahead that counts as blocking |
| WEATHER_SAND_LEE_CALM | 0.55 | opacity taken off at most in the lee ... |
| WEATHER_SAND_LEE_LEVELS | 3 levels | ... reached this far above the ground |
| sand streaks (unchanged) | up to 1400, 20-48 px, half width 0.6 px, opacity 0.30 x dust x sin(age/life) | |
| WEATHER_MOTE_MAX | 360 | debris motes in a 4K view (scaled by view area and dust) |
| motes | radius 1.1-1.8 px, colour (95,78,58) x (0.35 + 0.65 x ambient), opacity 0.55 (WEATHER_MOTE_ALPHA) x dust, speed 500-900 leptons/s, hops 6-14 px at 9-14 rad/s, life 1.5-3 s | |
| WEATHER_BIT_MAX | 1024 | shared pool of puffs, grit, leaves and glints |
| WEATHER_PUFF_RATE | 1.6 per cell of face width | building windward puffs |
| puffs | radius 5-8 growing to 16-24 px (2:1.5 ellipse), opacity 0.20 (WEATHER_PUFF_ALPHA) x dust, colour (214,184,140) x light, climb to roof height + 4-14 px in 0.8-1.2 s, then carried at up to 900 leptons/s, life 1.0-1.8 s, depth tested | |
| WEATHER_UNIT_WISP_RATE | 0.5 | standing vehicle wisps: radius 4 -> 12 px, opacity 0.12 x dust, rise to 28 px, life 0.8-1.2 s |
| WEATHER_GRIT_RATE | 14 x speed share | grit off a moving vehicle: streaks 8-16 px, half width 0.55 px, opacity 0.35 (WEATHER_GRIT_ALPHA) x dust x sin, colour (190,160,115) x light, 3-16 px up, 1800-2600 leptons/s, life 0.35-0.7 s |
| WEATHER_KICK_RATE | 4 x speed share | ground puffs under a moving vehicle: radius 3 -> 9 px, opacity 0.16 (WEATHER_KICK_ALPHA) x dust, rise to 14 px, life 0.6-1.0 s |
| WEATHER_FULL_SPEED | 20 leptons per game frame | speed counted as full |
| WEATHER_LEAF_RATE | 1.0 per tree | leaves: radius 1.0-1.6 px with a flutter squash, green (88,104,52) or brown (120,92,50) x light, opacity 0.75 (WEATHER_LEAF_ALPHA), from 28-60 px up, sinking 6-14 px/s, 700-1100 leptons/s, sway +-4 px, life 1.2-2.2 s |
| WEATHER_GLINT_RATE | 0.6 per visible Tiberium cell, at most 8 a frame | crystal glints: additive radius 1.2 px, species colour (spores' colours), gain 0.45 (WEATHER_GLINT_GAIN) x dust x sin, twinkle, 2-10 px up rising 4-12 px/s, 1200-1800 leptons/s, life 0.5-1.0 s |

Light factor for sand-coloured particles: 0.35 + 0.65 x scenario ambient, as for the streaks. The dust veil, warm cast and drift are unchanged (cap 0.28).

Cost (estimate, by reading):
- Per frame during a dust storm, the buildings, vehicles and terrain objects are scanned with a cheap projection first, then a few map reads per object in view.
- Each streak, mote and particle costs two cell lookups per frame for the look-ahead.
- At most about 2800 extra quads.
- The depth calibration and mask that rain uses also run during a dust storm (the puffs are depth tested).
- Nothing runs without dust.

### 9.6 Files changed (this pass)

- code/bgfxbackend.cpp/.h: view order, interface sprite layer composite, interface mask texture and `Backend_Set_Ui_Mask`, the weather operations moved before the glows.
- code/gpupost.cpp/.h: restore program and `GpuPost_Submit_Ui_Restore`.
- code/gpusprite.cpp/.h: `GpuSprite_Ui_Depth`, interface records, interface layer target and view.
- code/video.cpp/.h: interface scopes and the mask.
- code/shaders/fs_uirestore.sc (new); code/CMakeLists.txt and modernization/tools/build_shaders.ps1: shader list.
- code/ion.cpp: dust interaction.
- Hook lines:
  - code/tactical.cpp: `Video_Ui_Begin_Frame` and scopes in the foreground; names in `Draw_Waypoints`, `Draw_Rally_Points`, `Draw_Placement` and `Ui_Scope_Object`.
  - code/gscreen.cpp: a scope round buttons, messages and tooltip.
- Draw sites, one name each:
  - code/actionline.cpp
  - code/laser.cpp
  - code/combatfx.cpp (also the scope)
  - code/building.cpp (radial indicator)
  - code/msglist.cpp
  - code/cctooltip.cpp

No simulation, save or sync change: the scopes only copy and compare composite pixels and set a render flag. The dust code reads the map and the object lists and uses render-only random numbers. `LaserDrawClass::Draw_It` still draws its simulation random numbers exactly as before.

## 10. Dust storms cut sight (2026-11-14, simulation)

User decision: "Dust storm should reduce sight range".

**Rule.** While dust is in the air, every unit's, aircraft's and building's sight range, for every house (human and AI), in campaign, skirmish and multiplayer, is
`reduced = round(normal * (100*1024 - (100 - P) * dust) / 102400)`, then at least 2 cells and at most `normal`.
P = `[General] DustStormSightPercent` (default 60, built in; 100 turns it off; clamped 0..100). `dust` = 0..1024, so at full strength sight is P% of normal and it scales linearly as the storm fades in and out over the director's 60 s cross-fade. `normal` is the existing sight (veterancy and height bonus included, capped at 10 as before). Zero sight stays zero; sight 1 (landed aircraft) stays 1. Examples at full storm, P=60: 10->6, 8->5, 7->4, 6->4, 5->3, 4->2, 3->2, 2->2.

**Where.** `IonStormClass::Sim_Sight_Range` (ion.cpp) applied in `TechnoClass::Look_Range` and `TechnoClass::Look` (techno.cpp), `AircraftClass::Look_Range` and `AircraftClass::Look` (aircraft.cpp), and the wall-to-overlay reveal in `BuildingClass::Unlimbo` (building.cpp). Through Look_Range it reaches AI vision (aivision.cpp lookers), `Revealed_If_Seen_By_Player`, and `Discover_Seen_Objects` (scenario.cpp start). Not changed: weapon ranges, threat scans, retaliation distance (techno.cpp uses raw SightRange), stealth and sensors, the aircraft attack-reveal (`AttackingAircraftSightRange`), camera weapons, drop zones, trigger reveals, `AircraftFogReveal` for sightless aircraft, and the `Constrained_Look` object filter (it uses the unreduced range, a superset). Explored ground stays explored; with fog on, `Encroach_Fog` (every `FogRate` minutes) re-looks with the reduced range, so ground outside it fogs over at the normal cadence. Moving units re-look per cell as before. No forced re-look.

**Determinism.** `IonStormClass::Sim_Dust_Level` (ion.cpp) recomputes dust from `Frame`, the weather seed (hash of scenario name and the session `Seed`), the scenario `[Weather]` section, the theatre and the saved `IsActive` storm flag, through the same integer `Weather_Evaluate` the director uses (a gameplay ion storm forces 0, as in `Weather_AI`; on snow maps the value is the blizzard and `Sim_Sight_Range` uses `BlizzardSightPercent`). No floats, wall clock or render state; it does not depend on whether `Weather_AI` ran this tick. Cached per frame (key: Frame, seed, Active weather, override type and intensity, storm, snow); the value is a pure function of the key, so a stale cache entry from an earlier scenario still returns the right number.

**Determinism audit (2026-11-15).** Every input of `Sim_Sight_Range`, traced to its writers:

| Input | Writers | Same on every peer | Survives save/load |
| --- | --- | --- | --- |
| `Frame` | logic loop | yes | saved |
| session `Seed` (in the weather seed) | lobby host (netdlg2, netshare), spawner, CnCNet; single player and skirmish use `GetTickCount` (one machine) | yes in multiplayer | `WEATHERSEED` stream |
| `Scen->ScenarioName` (in the weather seed, upper-cased) | host's file name; `Find_Local_Scenario` only accepts an identical name; spawner name | yes | saved with the scenario |
| `[Weather]` Type, Intensity (and DayNight, DayLength, StartHour for `Sim_Darkness`) | `Weather_Read_Scenario_INI` while the scenario loads; `IonStormClass::Set_Weather` has no callers | yes (same map file) | now saved in `WEATHERSEED` (below) |
| theatre (snow test) | scenario `[Map] Theater` | yes | saved |
| Active weather (`Session.Type`, `Session.Options.Weather`) | lobby, skirmish setup, spawner, WDT | yes (lobby option) | `GameOptionsType` since save format 0x00020B |
| `IonStormClass::IsActive` | `Ion_Storm_Begin` / `Ion_Storm_End` from triggers and the director (sim tick, `Frame` and `Deferment` only) | yes | `IonStormClass::Serialize` |
| `Rule->DustStormSightPercent`, `BlizzardSightPercent` | rules files | yes (same ruleset) | read from the rules present at load |
| memoised chain `_Systems` | `Weather_System_Index`, keyed by seed and snow | derived | rebuilt |

Nothing on the path reads `PlayerPtr`, `Options`, the renderer, floats or the clock. The audit found one gap: after a load the `[Weather]` options were read again from the scenario file named in the save. A missing or changed file (a CnCNet `spawnmap.ini` replaced since, a regenerated random map, a deleted download) silently changed the schedule, and could differ between peers. The `WEATHERSEED` stream now carries them (below).

**Saves.** The session `Seed` was not in the save, so after loading in a new session the whole weather schedule (dust, rain, ambient) followed a different chain than before the save. Save_Game now writes a separate 4-byte `WEATHERSEED` stream in the save's structured-storage file, and Load_Game restores `Seed` from it before Post_Load_Game. CONTENTS and the version stamp are unchanged: older saves have no such stream and load exactly as before (with the old schedule-jump), and older builds ignore the extra stream. `Seed` is otherwise only read at game start, by the sync report and recordings. Multiplayer: every peer starts from the lobby/spawner `Seed` and the same files, so each computes the same dust and sight; there is no join-in-progress or network resync in this tree. The rules key is not in the save stream (same as NightAccuracyPenalty): a load uses the rules files present at load time.

Since 2026-11-15 the `WEATHERSEED` stream holds, after the 4-byte seed, a count (5) and five ints: `[Weather]` Type (override enum), Intensity, DayNight, DayLength in frames, StartHour. `IonStormClass::Weather_Config_Write` / `Weather_Config_Read` (ion.cpp) write and read them; `Weather_Post_Load` reads the scenario file as before and then replaces its values with the saved ones, clamped to the ranges `Weather_Read_Scenario_INI` allows. A save from before this has only the seed and loads as before (options from the scenario file). Older builds read only the seed and ignore the rest. The save version stamp is unchanged.

**Cost.** One integer evaluation (scenario-name hash plus a binary search of the memoised weather chain) per frame; every later call that frame is a cache hit. No map-wide work.

Files: code/ion.cpp, code/ion.h, code/techno.cpp, code/aircraft.cpp, code/building.cpp, code/rules.cpp, code/rules.h, code/saveload.cpp. Not run in game.

## Light wind storm (b36-wind-storm, 2026-11-16)

User request: "Light wind storm as a possible weather event condition (kicks up dust on the map, affects water and tree shaders). Works in all environments, but would kick snow in snow environments." Built, not run; nothing here has been seen on screen.

**What it is.** A look, not a simulation event. Rain, snow, ion storms and the dust storm or blizzard keep their places in the director's chain (the dust storm also cuts sight, section 10). The wind storm is a separate, render-only level, `IonStormClass::Render_Wind_Storm()` (ion.cpp), 0 most of the time up to 1 in the strongest gust of the strongest spell. It does not touch `Sim_Dust_Level`, sight range, the chain, the saved weather options or the checksum.

**Schedule (same for every player).** A pure function of `Frame`, the weather seed (hash of the scenario name and the session `Seed`, as the director) and the scenario's `[Weather]` section; no wall clock, no sync random generator, nothing saved or sent. Time is cut into epochs of 9 minutes (6 with `WindStorms=Yes`). Each epoch hashes (seed, epoch) to decide whether a spell happens (40 percent; always with Yes), its length (2.5 to 5 minutes; 2.5 to 4 with Yes), its start (at least 45 s into the epoch, so spells never overlap and none starts in the first 45 s) and its strength (0.60 to 1.00). A spell swells in and out with a 30 s smoothstep. Inside it the level is `strength x (0.15 + 0.85 x gust)`; the gust is two octaves of hashed value noise (knots every 105 and 37 frames, 7 s and 2.5 s) shaped by a smoothstep from 0.30 to 0.80, so lulls and gusts of several seconds alternate. It reads `Frame` plus the render fraction, so it freezes when the game pauses.

**Combination with other weather.**
- Active weather off in the lobby or skirmish setup: no wind storm.
- Rain and snow: allowed. Rain leans up to 90 percent further at a full gust (`WEATHER_WIND_RAIN_LEAN`); falling snow takes up to 45 percent of the blizzard's drift, fall speed and density (`WEATHER_WIND_SNOW_SHARE`).
- Ion storm or dust storm or blizzard: the wind level is multiplied by 1 minus the larger of their levels, so it fades out as they rise and they supply the wind themselves.
- Pinned weather (`[Weather] Type` other than Auto): no wind storm in Auto mode, because the author chose the weather; `WindStorms=Yes` or `Always` overrides that.
- Maps ask for or forbid it with `[Weather] WindStorms=Auto | Yes | Always | No` (default Auto). Read in `Weather_Read_Scenario_INI`; not added to the `WEATHERSEED` stream, so a load re-reads it from the scenario file (a missing file gives Auto). The only look-affecting limit: a save made with Yes loaded after the map file changed shows Auto.
- No options row: the existing weather effects have none (only the lobby rule "Active weather" and the "Weather and events" ambient volume), so none was added.

**What it drives (all gust by gust).**
- Dust: the dust storm's own particle code (ion.cpp `Weather_Render`, GPU path) runs at `WEATHER_WIND_DUST_SHARE` 0.5 of a full storm: sand streaks (up to 700 of 1400, so at most 0.15 opacity), tumbling debris motes, puffs up the windward faces of buildings, grit and ground kicks from moving vehicles, leaves off trees, crystal glints off Tiberium. They ride over and split around buildings as in the storm. In the snow theatre the same particles are blown snow powder, and falling snow drives sideways as above.
- Low dust clouds: the GPU dust bank overlay (the same banks as the storm: warm cast and sandy veil, white-out veil in the snow theatre) runs at 0.30 x the wind level (tactical.cpp), so at most a 30 percent strength storm haze. The banks drift 1.2 x the wind level faster, on a clock integrated over game time (tactical.cpp `dust_clock`) so a change of speed never jumps them; the clock restarts from game time on a new game, a load or a jump, so every player's banks start in the same place. The blizzard's bank speed (4 x) is now reached by the same integrated clock as the dust level rises, not fixed on a snow map.
- Trees: `spritefx.cpp` `Ensure_Frame` passes `max(storm, 0.7 x wind)` as the sprite pass's storm value, so the foliage gain rises by up to 0.7 x `STORM_GAIN` at a full gust, straight from the gust (no slow easing). The per-tree flutter's phase is integrated on the CPU (`_FlutterPhase`, sent in `u_spriteFx[7].w`) at `FLUTTER_SPEED x (1 + 0.7 x storm)`, so a gust speeds the flutter up without jumping it.
- Grass: `gputerrain.cpp` `Ground_Step` takes the storm target as at least 0.75 x wind (eased over about 6 s, so grass follows the spell more than each gust).
- Water: `Water_Fill_Params` (shared by the terrain pass and the light pass's reflections): both wave layers' height x (1 + `WIND_CHOP` 0.55 x wind), shore foam opacity x (1 + `WIND_FOAM` 0.45 x wind), the foam line's fall-back reach x (1 + `WIND_FOAM_REACH` 0.35 x wind). Mist (`Water_Step_Mist`) is driven away as the wind passes 0.125 to 0.25. Wave speed and phase are untouched, so nothing jumps. No new open-water whitecaps (the water has foam only at shores and falls).
- Sound: `ambience.cpp` `Scan_Weather` drives the existing wind bed at the larger of the dust level and 0.8 x the wind level (`Wind_Bed`, wind01.wav; `Blizzard_Bed` once a blizzard is above 0.05), so the bed never drops when a dust storm takes over; the muffling follows the dust level only. Other wind samples exist in Ambient (w_lite_loop, w_med_loop, w_high_loop) but were not auditioned or given a profile.

**Cost (by reading).** One integer-and-float evaluation per rendered frame (about ten hashes; cached per frame and fraction). Outside a spell nothing else runs. During a spell: half the dust storm's particle work (at most about 700 streaks, 180 motes, a few hundred puffs and leaves, each with two cell lookups per frame, and the depth calibration the rain already runs), two more full-view quads in the dust overlay, and the rest are uniform changes (no extra draws or texture reads). The frame is CPU-bound, so the particle loop is the only cost that matters.

**How to see it.** Edit a scenario or skirmish map file and add `[Weather]` with `WindStorms=Always` (blows at once and does not stop; strength 0.85, so full gusts show in a few seconds) or `WindStorms=Yes` (a spell within the first 3 to 6 minutes). Needs the GPU world view (Modern HD). Try it in the snow theatre for the powder, beside water for the waves and foam, near trees for sway, and in `Type=Rain` with `WindStorms=Yes` for leaning rain. Without edits, Auto spells start on their own: expect one in roughly every second or third 9-minute stretch.

**Particle counts.** The sand streak and mote counts, the falling-snow count and the snow spawn band follow `Render_Wind_Storm_Peak()` (the spell's swell without its gusts); the gusts change only opacity, drift and lean. A lull therefore dims the particles instead of deleting them in mid-flight, and the counts change only over the 30 s swell, as they do when a blizzard builds. The cost is the peak count for the whole spell (still at most half a full dust storm).

**Limits.** Look values are guesses, never seen. The CPU weather fallback (frame checksums on, no GPU post layer) shows none of the wind storm, as it shows no sand today, and `Render_Wind_Storm()` returns 0 there, so the classic view hears no wind bed either. Rain at a full gust in heavy rain slants up to about 270 px over its fall against a 240 px spawn margin, so the highest drops can leave a thin bare strip at the upwind edge. Snow theatre: `Render_Is_Blizzard()` is true for the whole theatre, so the sprite pass's storm target (spritefx.cpp) and the terrain view's `Storm` (tactical.cpp) are at a full storm on every snow map, before this work; trees there already sway at the storm level and the wind storm adds nothing to them, and shore mist never shows. Direction is the director's one fixed wind (`Render_Wind`); gusts change only strength. Heavy gusts steepen the water for the whole map at once. Foliage sway is the sprite pass's existing shear: its response is the existing storm gain scaled, not a new motion.

Files: code/ion.cpp, code/ion.h, code/gputerrain.cpp, code/gputerrain.h, code/tactical.cpp, code/spritefx.cpp, code/ambience.cpp, manual/changes/light-wind-storm.md.

## The hour's weather look and ion storms (m20-daylight, 2026-11-19; built, not run)

The day by the hour, the weather modifiers on it, fog, haze and the replace-not-stack rule for map lighting are
in `gpu_lighting.md` section 20. What changed in this document's subjects:

- **Map lighting.** While the Definitive day-night clock runs, the clock and the weather replace the map's
  ambient and tint (section 5 of the concept): the map's own lighting only picks the clock's start (night
  maps 21:00, dusk maps 16:30, others 07:00 to 10:00). Weather only darkens, desaturates and cools the hour.
  Classic, CnCNet, `[Weather] DayNight=no` and saves made before 0.2.11 keep the old stacking.
- **Fog.** A render-only weather: morning fog on one dawn in three, and `[Weather] Type=Fog` for a map that
  wants it all day (clear for the simulation, no sight loss).
- **Ion storm rain.** An ion storm's precipitation is 750 (was 480), so its rain reads as a downpour. Under the
  Definitive rules a save made before 0.2.11 and a map with `[Weather] DayNight=no` keep 480, because the older
  ambient path reads the rain level there.
- **Ion storm interference.** Bursts of 80 to 200 ms on each ion storm lightning flash and at random while
  one rages (`IonStormClass::Render_Interference`, wall clock, own hash). The picture: shifted row bands,
  a 1 px colour split and static over the world view only (atmosphere pass, never the interface). The radio
  side was replaced by c22 (section "Ion storm radio and jukebox" below).
- **Cloud shadows** fade with daylight under the hour table.

Left out at the time: the ion cloud layer, the GPU lightning bolt, metal radiance and violet dust rain. o20-display
added them (next section).

## Ion storm clouds, bolts, radiance and dust rain (o20-display, 2026-11-19; built, not run)

All four are GPU world view only and render-only, and all read the ion storm look `IonLevel` (0..1024) times the
Developer page's ion storm slider (`IonStormClass::Render_Ion_Storm`, `[Developer] IonStorm`; 0 % turns them
off). Accessibility "Reduce flashes" (`IonStormClass::Render_Ion_Calm`) makes them calm: no flicker, no arcs, no
flash light in the cloud, bolts at half strength.

- **Cloud layer** (`fs_worldfx_scene.sc` `Atmos`, `u_fxAtmos[5..6]`; fed by `ion.cpp` `Weather_Atmosphere`). Two
  layers of value noise on the ground plane (2:1), anchored to the map and drifting with the wind on game time
  (26 px a game second, the second layer 1.6 times as fast and offset), multiply the world by a violet-grey
  (0.50, 0.46, 0.66) with a darkness of 0.30 at a full storm (`WEATHER_ION_CLOUD_DARK`): 40 % of that
  everywhere, the rest under the cloud cores. A lightning flash lights the cloud from inside within about
  600 px of the strike (additive violet-white, 0.30 times the flash envelope under the cores). The atmosphere
  pass runs whenever the cloud is on; it never touches the interface.
- **Bolts** (`shaderfx.cpp` `Draw_Bolt_Segment`, `Bolt_Light`). The ion storm bolt was already a GPU beam with a
  FLASH light at the strike. It now forks: about one segment in five above the strike throws a two-piece branch
  down and to one side, 0.9 to 1.5 segment lengths long, at 55 % of the trunk's strength and 60 % of its width
  (`BOLT_FORK_*` in `shaderfx.h`), shaped by a hash of the segment so it holds still. Trunk, branches, strike
  light and the ground flash around the strike (`frame.FlashNear/Far`) follow the slider (capped at 1.5x).
- **Radiance on metal** (`fs_gpusprite.sc`, weathered records, `u_spriteWx[8]`). Vehicles, aircraft and
  structures the player sees normally (the weather-on-surfaces tag; cloaked and disguised objects never) take
  an additive violet-blue (0.55, 0.45, 1.00) sheen of 0.12 at a full storm (`GpuSurfaceLook::ION_SHEEN`) times
  the pixel's metal share: structures and objects from the baked spec nibble (0.15 + 0.85 spec), voxel vehicles
  0.55 to 0.90 by how far the hull faces up, TC32 frames 0.35. House colour keeps most of its own colour. A band
  crawls over each object (35 % to 100 % of the sheen), flickering per object in 0.3 s steps; on one object in
  six at a time a thin arc of 0.45 (`ION_ARC`) runs over the bright metal for 80 ms.
- **Violet dust rain** (`ion.cpp` sand streaks and grains). At a full ion storm the dust storm's streaks and
  grains run at 30 % of a full dust storm (`WEATHER_ION_DUST_SHARE`), tinted violet-grey; mixed with a real dust
  storm the tint follows the ion share. None on snow maps. The puffs, grit and other emitters still follow dust
  storms only.

Left out: the "double within 6 cells of a strike" radiance boost of the concept, a separate slider per piece,
and any change to the classic CPU view.

## Ion storm radio and jukebox (c22-ion-audio, 2026-11-20; built, not run)

While an ion storm is on, radio-borne audio is heard as through a failing radio. Presentation only: no
simulation state, nothing saved, noise from the stage's own xorshift generator seeded from the wall clock.

- **Storm value.** `Ion_Radio_Game_Level` (code/ionradiogame.cpp) takes the larger of the weather's ion level
  (`IonStormClass::Weather_Ion_Level`, 0..1024, the Definitive scheduled storm with its rise and fall) and the
  simulation storm (`Is_Ion_Storm_Active`, counted as a full storm; it is read on its own because snow maps keep
  the weather's ion level at 0). The value eases on the wall clock: 5 s from none to full, 8 s back, so a
  scripted storm fades in and out rather than switching. Each lightning flash (`Weather_Flash_Serial`) during a
  storm gives a 450 ms crackle envelope. It is 0 when the option is off or outside a running game
  (`GameActive`, `Scen`, not `ScenarioInit`), so menus, the score screen and the map select stay clean.
- **DSP stage** (code/ionradio.cpp `Ion_Radio_Process`, float and 16-bit). Per sample: a signal envelope opens a
  squelch, so static only rides on a signal and silence stays silent; static (steady hiss plus random bursts and
  the lightning pops) is added before the band filter; a one-pole high-pass and a two-pole low-pass narrow the
  band; a warble dips the level and the low-pass corner; voices lose bits and are sample-held, harder during a
  garble; a dropout gate pulls the level down with a 0.5 ms smoothing. The filtered signal takes over from the
  dry one as the storm rises (fully at a third of a storm for voices). At zero storm and zero crackle the stage
  returns at once and the samples are untouched bit for bit.

| Bus | Band at full storm | Static | Dropouts a second (full storm) | Garble | Warble |
| --- | --- | --- | --- | --- | --- |
| Unit voices | 450 Hz to 2.6 kHz | hiss 1.6 %, bursts 0.6 + 2.4 a second | 1.8, 15 to 110 ms, down to 5 % | 1.0 a second, 60 to 250 ms, 4-sample hold, 6 bits | 10 % at 6.5 Hz |
| EVA and CABAL (storm counted at 70 %) | 310 Hz to 4.8 kHz | hiss 0.8 %, bursts 0.5 + 1.1 a second | 0.7, 15 to 80 ms, down to 32 % | 0.4 a second, 60 to 180 ms | 4 % at 6.5 Hz |
| Music | 260 Hz to 4.2 kHz | hiss 1 %, bursts 0.3 + 1.2 a second | 0.8, 15 to 70 ms, down to 15 % | none | 22 % at 4.5 Hz |

  Rates and levels scale with the storm and with a per-line reception quality (0.6 to 1.3, picked when the line
  starts), so two lines in the same storm sound different.
- **Where it runs.** The DirectSound mixer (code/dsaudio.cpp `Radio_Process_Block`) processes each block as it is
  decoded, with one state per sample voice reset at every start: the music streams (the jukebox; the stream is
  only filtered, so the track keeps its position and the playlist is unchanged), EVA (the speech buffer) and
  the stock unit responses, which `TechnoClass::Response_Select/Move/Attack` now play through
  `Radio_Sound_Effect` (code/voc.cpp), marking the sample as a radio voice. It lags the picture by up to a
  quarter of the play buffer. A block can hold a whole short line (up to 96 KB, about 2 s of speech), so the
  storm level is fixed for that line and the crackle is run down along the block in 20 ms slices
  (`Ion_Radio_Crackle_After`): a line that starts just after a strike crackles for the first 450 ms at most, and
  a strike during a line already decoded is not heard on it. The spatial engine (code/spatialaudio.cpp) plays radio voice lines (unit chatter
  and the extended responses, `SpatialAudio::Play_Voice` with `radio` true) on a second voice group that feeds a
  custom miniaudio node running the same stage on the mixed bus; there the quality changes every 0.4 to 1.6 s.
- **Left clean.** World sounds (weapons, explosions, ambience), building select sounds, responses and chatter
  from buildings and civilian infantry (they are not radio users; `Response_Voice` in techno.cpp and
  `Radio_User` in unitchatter.cpp), multiplayer taunts and the menus. Captions are separate and
  keep the full text.
- **Option.** Audio page, music group, "Ion storm interference" (`[Audio] IonStormInterference`, default yes),
  the existing row. It is presentation, so it applies under every ruleset, including Classic and CnCNet,
  wherever an ion storm happens (those rulesets have only the simulation storm). Accessibility "Reduce flashes"
  no longer turns the radio effect off (the picture interference still follows it).
- **Cost.** Nothing at zero storm. During a storm, a few multiplies and one sine per frame on the voices and the
  music only.
- **Test.** tests/ionradio: bit-exact passthrough at zero, determinism for a fixed seed, bounded output for
  silence in and a static tail that dies away, a tone changed but within full scale.

Files: code/ionradio.h, code/ionradio.cpp, code/ionradiogame.cpp, code/dsaudio.cpp, code/dsaudio.h, code/voc.cpp,
code/voc.h, code/techno.cpp, code/spatialaudio.cpp, code/spatialaudio.h, code/unitchatter.cpp, code/options.h,
tests/ionradio, tests/CMakeLists.txt, manual/changes/ion-storm-radio-interference.md.

## Two storm looks: ordinary and Tiberium-charged (e22-ion-look, 2026-11-20; built, not run)

The user: "Ion storms are intended to be influenced by tiberium interference. The lightning should be skewing
green and the light effects should reflect the lore. The current visual is great for a regular storm or as part
of the weather cycle though so I wouldn't call for its elimination."

- **Which storm is which.** Every ion storm is Tiberium-charged: a gameplay ion storm
  (`IonStormClass::Is_Ion_Storm_Active`: a mission trigger, or the weather director) and the weather cycle's
  visual-only ion system (`IonLevel` above 0). Since u22 the visual-only ion system is seen on Classic and
  CnCNet only: under the Definitive rules a cycle ion system is a gameplay storm, or in the campaign and the tour
  without the map flag a heavy thunderstorm (see "Ion storms are real storms"). Since y22 a Definitive skirmish or
  network match with the lobby's "Ion storms" off draws it as the regular storm, in the ordinary (violet) look (see
  "Regular storms and the lobby's Ion storms"). The ordinary look stays for the cycle's
  thunderstorm (heavy-rain flashes) and for a `Lightning_Bolt` trigger outside a storm. The violet-grey ion
  cloud, violet radiance and violet dust rain of the sections above are no longer drawn at a full ion storm;
  their colours remain as the ordinary palette row.
- **One parameter.** `IonStormClass::Render_Tiberium_Charge` (0 ordinary .. 1 charged) eases toward its target,
  which is 1 in a gameplay storm and otherwise `IonLevel` / 256 capped at 1 (`WEATHER_CHARGE_FULL_ION`), with a
  time constant of 2.5 game seconds (`WEATHER_CHARGE_EASE_S`; about
  7 s to settle), on whole game frames, so it holds while paused and starts settled after a load.
  `Render_Storm_Palette` blends the two rows of `STORM_PALETTES` (ion.cpp; `StormPaletteType` and
  `StormKindType` in ion.h) by it, and every storm colour below reads that palette. The ordinary row holds the
  colours used before, so a charge of 0 draws exactly what it drew before. Existing accessors
  (`Render_Ion_Storm`, `Weather_Ion_Level`, `Render_Interference`) are unchanged.

| Piece | Ordinary | Tiberium-charged | Where |
| --- | --- | --- | --- |
| Bolt glow around the white core | (0.94, 0.94, 1.00) | (0.55, 1.00, 0.62), fading to (0.22, 0.85, 0.38) after the bolt's hold | `shaderfx.cpp` `Draw_Bolt_Segment` (the beam shader keeps the core white) |
| Strike light on ground, buildings, units | (0.94, 0.94, 1.00) | (0.62, 1.00, 0.66) | `Bolt_Light` |
| Screen flash gain | (0.90, 0.95, 1.00) | (0.74, 1.00, 0.80) | `Weather_Render` `frame.FlashColor` |
| World grade at a full storm (the ambient cast) | (1, 1, 1) | (0.94, 1.10, 0.84) | `Weather_Render` `frame.Grade`, times the ion storm look capped at 1 |
| Cloud layer colour | (0.50, 0.46, 0.66) violet-grey | (0.42, 0.55, 0.50) green-teal | `fs_worldfx_scene.sc` `u_fxAtmos[7]` |
| Light in the cloud at a strike | (0.62, 0.56, 1.00) | (0.48, 1.00, 0.64) | `u_fxAtmos[8]` |
| Luminous veins in the cloud | none | 0.07 at a full storm, in the cloud-light colour | `u_fxAtmos[7].w` |
| Radiance on metal | (0.55, 0.45, 1.00) | (0.42, 1.00, 0.60) | `fs_gpusprite.sc` `u_spriteWx[9]` |
| Rain shift at a full storm | (-25, -55, 0) | (-55, -12, -48) | `Weather_Render` rain colour |
| Dust rain streaks / grains | (158, 146, 196) / (88, 78, 118) | (138, 176, 148) / (70, 98, 78) | `Weather_Render` sand and motes |
| Tiberium answering a strike | none | 0.45 of the strike light | `shaderfx.cpp` `Bolt_Tiberium_Answer` |
| Classic view flash target (565 share) | (29/31, 60/63, 1) | (24/31, 1, 26/31) | `Weather_Flash_LUT` and its SSE2 loop |
| Classic view bolt inner / outer | (240, 240, 255) / (230, 230, 240) | (225, 255, 232) / (120, 225, 150) | `Lightning_Bolt` (`STORM_CPU_BOLT_*`) |

- **Veins.** Thin ridges along the mid-line of a third noise field in the thick cloud, pulsing slowly (about
  3.7 s period, phase varied by the cloud noise) and several times brighter near a strike for the flash's
  envelope. Steady and without the strike boost under Reduce flashes.
- **Tiberium answer.** Each visible Tiberium cell within 3 cells of a charged strike (at most 10;
  `BOLT_TIBERIUM_*` in `shaderfx.h`) gets a small FLASH light (reach 320 leptons) on its crystals in the
  cloud-light colour, rising over the first fifth of the bolt's life and gone by its end, weaker with distance
  (40 % at the edge). Blue Tiberium answers in the same green.
- **Scaling.** Everything follows the existing Developer page row "Ion storm interference" (`[Developer]
  IonStorm`) as before. No new option row, INI key or Developer row: the Developer page has strength sliders
  only, no colour rows, so the palette stays as named constants.
- **Classic CPU view.** The flash target and the bolt colours follow the same storm kind. The bolt colour is
  chosen when the bolt is made (`IsActive`), the flash target from the charge. Rain, cloud, radiance and dust
  rain do not exist there.

- **Ambient cast.** The hour table's ion storm tint (-6 / -10 / +16 percent points) is simulation state and stays
  violet in the cell lighting. The cloud layer alone moves the open ground by about 1 %, so the palette's world
  grade carries the cast: over that tint it leaves the ground at about (0.88, 0.99, 0.97) of its clear-weather
  colour. GPU world view only.

Left out: Tiberium species colours for the answer, and any change to the light-source flash in light.cpp
(intensity only).

Files: code/ion.h, code/ion.cpp, code/shaderfx.h, code/shaderfx.cpp, code/gpupost.h, code/gpupost.cpp,
code/gpusprite.h, code/gpusprite.cpp, code/shaders/fs_worldfx_scene.sc, code/shaders/fs_gpusprite.sc.

## Ion storms are real storms (u22-ion-storm, 2026-11-20; built 0.2.28)

The user: "Ion storm are supposed to ground flying units. and be announced when they're incoming, disable radar
and threat level detection." Design: `_triage/t22-ion-gameplay.md`; lane note: `_triage/done/u22-ion-storm.md`.

Since y22 the cycle raises these storms only when the lobby's "Ion storms" is on; the rest of this section
describes such a storm. "Regular storms and the lobby's Ion storms" below has what changed.

Two gates in `code/rulegate.h`, defined in ion.cpp. `RuleGate::Ion_Storm_Rules()` is the Definitive ruleset
outside the campaign (`Session.Type != GAME_NORMAL`). `RuleGate::Weather_Ion_Storms()` is that and not a World
Domination Tour battle. Classic and CnCNet are unchanged.

- **Every cycle ion system is a storm** (`Weather_Ion_Storms`). The director raises a gameplay storm for every
  ion system of the weather chain, whatever the map's `[SpecialFlags] IonStorms=`. "Active weather" (lobby, on
  by default) stays the switch: off, there is no weather and no cycle storm; scripted storms still run. The
  storm is the stock one: the 31-second warning (`IonStormWarning`) spoken and shown twice, then aircraft in the
  air crash, aircraft on the ground stay down and cannot fire, airborne jump jets die, grounded ones walk, new
  aircraft land beside the helipad, hunter seekers are exempt, radar is down for every player but an observer,
  lightning strikes. It lasts the ion system's length less the warning (at least 30 s). The log line
  "Weather: ion storm warned at frame ..." marks each one. About one storm an hour on a temperate map.
- **Snow maps** (`Weather_Ion_Storms`). The snow chain gains ion systems (`Weather_Next_Type`: from overcast 12 in
  100, from heavy snow 15 in 100), about 0.96 an hour, as on temperate maps. Blizzards stay. The storm keeps its
  ion level on snow, flashes, and falls as snow (`Weather_Render`). A scripted storm on a snow map now also has
  the storm look there.
- **Campaign and tour** keep the old rule (triggers, and the cycle on flagged maps that are not snow maps). On
  the Definitive ruleset a cycle ion system there that raises no storm is drawn and lit as a heavy thunderstorm
  (`Weather_Drawn_Type`), so no ion storm is seen that does not ground aircraft. A map's pinned
  `[Weather] Type=IonStorm` look is unchanged: a look, never a storm.
- **Dropships fly through** (`Ion_Storm_Rules`, `FlyLocomotionClass::Is_Ion_Sensitive`): Orbital Drop, Disc
  Arena, Horde Defence and the support drop keep their deliveries.
- **Support powers held** (`Ion_Storm_Rules`, `SuperClass::Is_Storm_Bound`): Radar Scan, and Air Raid and Seed
  Tiberium (their aircraft come from the map edge and would fall), cannot be used while a storm rages. Nothing is
  spent and the charge stays. The sidebar card's badge reads ION STORM; the HUD support card shows as offline,
  its tooltip ION STORM. A click on a held Air Raid or Seed Tiberium speaks EVA's original "Air power will be
  ineffective during ion storms" (`00-N072`; CABAL has no such line and says nothing). A support drop by
  dropship or by tunnelling transport still comes. An order that reaches the simulation just after the storm
  breaks is refused in `SuperClass::Discharged`; a computer house asks again on its next pass.
- **Threat sensors offline** (no gate needed: the sensors exist only in YRPARITY.INI). The Threat Rating Node and
  Civilian Array draw no attack or approach lines during a storm and their tooltip reads "(offline)"
  (`Sensor_Online`, threatsensor.cpp). The directional threat glow and the radar's threat marks already need
  the radar.
- **Announcements** (`Ion_Storm_Rules`; the lines also need "New announcer lines", default on). The warning is
  the original "Ion storm approaching" (`00-I176`). When the storm breaks: "Ion storm in progress. Aircraft
  grounded." (`VOX_ION_STORM_ACTIVE`) beside the original "Warning: Ion Storm here!". At the end: "Ion storm has
  passed." (`VOX_ION_STORM_CLEAR`, both voices) and the message "Ion Storm abating: aircraft and radar
  restored." The original said nothing at either point. Each machine speaks for itself inside the synced storm
  start and end, so every player and observer hears each line once. See `announcer_lines.md`.

**Determinism and saves.** New simulation inputs: the ruleset, `Session.Type`, `Session.IsWDT`, the saved storm
flag and the map's special flags, the same on every peer. The weather chain stays a pure function of frame,
seed, theatre and the gate; the chain's theatre key (on snow maps) and the `Sim_Dust_Level` cache key carry the gate. No new saved
field, event or save format value. A Definitive save made during a visual ion system keeps it visual until the
next system; a snow, campaign or tour save may show different weather from the load frame on.

Left out: computer houses do not send aircraft home on the warning (an `aifix.h` decision), and there is no
automatic landing for the player; the warning is the stock way to land in time.

## Regular storms and the lobby's Ion storms (y22-weather, 2026-11-20; not built, not run)

The user, after 0.2.28: "Ion storms don't belong in the regular weather cycle, regular storms do. Non-destructive
lightning may be used for those." and "ADDENDUM: Ion storms can be toggled/forced in lobby too, it's just an option
in the weather cycle." Lane note: `_triage/done/y22-weather.md`.

Everything below is the Definitive ruleset outside the campaign and the tour (`RuleGate::Weather_Ion_Storms`).
Classic and CnCNet, the campaign and the World Domination Tour play as in 0.2.29.

- **Lobby rule "Ion storms"** (On or Off), beside "Active weather" in the skirmish setup (the place after the last
  rule, below Active weather) and in the local network room (on Active weather's row; a guest sees ON or OFF there).
  It starts as the map's own `[SpecialFlags] IonStorms` (`Map_Has_Ion_Storms`, netshare.cpp) and stays the host's
  choice once clicked, for any map, until the screen is opened again. `GameOptionsType::IonStorms` holds -1 (the
  map's), 0 or 1; it travels in the game-options string after Multiple build queues, and `SPAWN.INI [Settings]
  IonStorms=Yes|No` sets it for a launched match (no key: the map's). With Active weather off, or on another ruleset,
  the box cannot be changed and shows what the map does.
- **Into the match.** As the scenario is read, `IonStormClass::Weather_Lobby_Ion_Storms` sets
  `Scen->Special.IsIonStorms` to the choice, or to the map file's `[SpecialFlags] IonStorms` when the lobby left it
  (-1), after the global `Special` has been copied over it; the global `Special` is not changed, so nothing carries
  over into a later Classic, CnCNet or campaign game. (A multiplayer read always replaces the map's special flags
  with the global ones, so the map's flag has to be read from the file here.) The director reads only
  `Scen->Special.IsIonStorms` (`Weather_Cycle_Ion_Is_Real`). The special flags are already saved with the scenario,
  so a saved game keeps the choice without a new save format value. The old `RECORD.BIN` recording carries no lobby
  rule, this one included.
- **On.** As 0.2.28: every ion system of the cycle is a gameplay storm, on every theatre (the snow chain keeps its
  ion entries), with the warning and "Ion storm approaching", the break and its line, aircraft grounded as stock,
  radar and threat sensors down, held powers, dropships flying through and the all-clear.
- **Off.** The temperate chain keeps its slots, but an ion slot is drawn as `WSYS_STORM` (`Weather_Drawn_Type`): a
  heavy thunderstorm (cloud 1024, rain 1024 times the system's intensity, as `WSYS_HEAVY`) that keeps the violet
  storm look (ion look 1024: the violet-grey cloud layer, violet radiance on metal, violet dust rain and rain tint,
  and the violet cast of the hour table). The Tiberium charge stays 0 (`Render_Tiberium_Charge`), so it is the
  ordinary palette row. No gameplay storm is raised and there is no warning. `Weather_Ion_Level` is 0 in a regular
  storm; since bb22 the storm has a light interference of its own (next section). It counts as rain
  for the weather state (`CurrentWeather`), so the rain bed plays under it. The snow chain has no ion entries (the
  chain before u22). A map's scripted storms still come and are real, Tiberium-charged storms.
- **Harmless lightning** (`Weather_Harmless_Strike`, `Weather_Harmless_Bolt`, ion.cpp, render-only), whichever way
  the rule is set, in every regular storm: the cycle's own flashes (thunderstorms and the violet storm, scheduled
  from the weather hash as before, with their thunder crack and the ambient roll) become ground strikes two times
  in three. The strike point is open ground in the middle of the player's own view (the central 60 % across, 25 % to
  80 % down; no building or unit in the cell, not shrouded; six tries, otherwise only the flash). The bolt is the
  stock zigzag climbing to 200 levels, from the weather hash, drawn as `FX_LIGHTNING` segments in the GPU world
  view (ordinary blue-white palette) or as lines in the classic view, with no light registered, and the screen
  flash is centred on it. It does no damage, makes no explosion, debris or crater, uses no simulation random
  number and writes no simulation state; each player sees strikes in their own view. A gameplay ion storm keeps its
  own stock bolts, and none are added while ion interference is above 0 (its warning and its fade). At a full violet storm a flash comes about every 13 s, so a strike about every 20 s; in a heavy
  thunderstorm about every 45 s.

**Determinism.** New simulation inputs: `Session.Options.IonStorms` at scenario read (the same on every peer: sent
in the options string, or read from the same `SPAWN.INI` values) and `Scen->Special.IsIonStorms` afterwards (saved).
The chain stays a pure function of frame, seed, theatre and the flag (the chain key and the `Sim_Dust_Level` cache key
carry it). The lightning strikes are presentation: they are chosen in `Weather_Render` from the flash serial, the
frame and the local view.

Left out: the ion storm rule is not remembered between screens or sessions; the original LAN dialogs have no box
for it (the v2 local network room has); a guest whose map is still arriving shows OFF until the file is there.

## Light interference in regular storms (bb22-storm-interference, 2026-11-20; not built, not run)

The user, after 0.2.30: "Light interference might be interesting for storms." Lane note:
`_triage/done/bb22-storm.md`. Presentation only; no simulation input, state or random number.

- **Which storms.** The violet regular storm (`WSYS_STORM`) only. Its level is `IonStormClass::Weather_Storm_Level`
  (ion.cpp): the weather's ion look, 0..1024, when `Weather_Regular_Storms()` holds and no gameplay storm is active,
  otherwise 0. Clear weather, overcast, light and heavy rain, the grey thunderstorm and dust storms have an ion look
  of 0, so they get none. Classic, CnCNet, the campaign and the tour have no regular storm, so nothing changes there.
- **Strength.** `IonStormClass::STORM_INTERFERENCE` = 0.33 (ion.h): a regular storm interferes at a third of an ion
  storm at the same strength.
- **Picture** (`Weather_Interference_Step`, `Render_Interference`). Each lightning flash gives a burst of 80 to
  200 ms at 0.33 of an ion storm's. Between flashes random bursts come half as often as in an ion storm
  (`WEATHER_STORM_INTERF_BETWEEN` = 0.5) at half the flash burst's strength (0.165). None below a fifth of a storm
  (as for ion storms) and none with Reduce flashes.
- **Radio and music** (`Ion_Radio_Game_Level`, ionradiogame.cpp). The eased storm value aims at 0.33 times the
  storm level, so at a full storm voices, EVA and the jukebox hear a third of an ion storm's band narrowing,
  hiss, bursts, dropouts, warble and garble. The 450 ms crackle on each flash peaks at 0.33 of what an ion storm
  gives at the same level (`Crackle_Peak`; at a full storm 0.33 against a steady 0.33, so the flash is clearly
  heard over the steady noise). The fade after a storm keeps the storm's share. It follows the Audio row "Ion storm
  interference" (`[Audio] IonStormInterference`) as the ion storm effect does.
- **Ion storms** are unchanged: with a gameplay storm or a cycle ion storm (lobby rule on) the share is 1 and the
  values are the 0.2.30 ones.

## Mutated environment by terrain (sky-1303, 2026-12-04; render only)

Owner: "If the map terrain selection is mutated/mutant as are many default TS one, yes!" A map that names no
environment (`[Weather] Environment=`) and is not a generated map (`[RandomMap] Biome=`) gets the Mutated
environment when its terrain is mutated. Code: `code/mutatedmap.h` (pure, `tests/mutatedmap`), `ion.cpp`
`Weather_Mutated_Counts` and `Atmo_Env`.

- Counted once per scenario read or load (cached on the atmosphere epoch), one pass over the map's cells: crystal
  ground, its LAT and crystal cliff pieces; swamp and its LAT; blue mold and its LAT (tile sets from the theatre
  INI's `CrystalTile`, `ClearToCrystalLat`, `CrystalCliff`, `SwampTile`, `WaterToSwampLat`, `BlueMoldTile`,
  `ClearToBlueMoldLat`); Tiberium flora (FONA terrain objects and the mutated flora stages); veins, veinhole and
  veinhole dummy overlay, veinhole terrain. Each cell counts once.
- Mutated when those cells are at least 10 per thousand of the map's cells, on the temperate theatre only.
- The debug log names the counts: `Weather: map terrain mutated N of M cells (...), P permille`.
- The stock maps it picks are listed in `_triage/progress-sky-1303.md` (30 of 98: 15 missions, 15 skirmish maps).
- After a load the count comes from the map as saved.

## Environment banks (wave 1400, sky-1303)

The low banks of the environment atmosphere (`atmosphere.h` `STYLE_BANK`: ground mist, ice fog, valley mist,
Tiberium gas) are drawn by `ion.cpp Atmo_Update_Emit` as wisps of shape kind 9 (`fs_weather.sc`).

- Size: `KindInfo::Size` world pixels (150) times the particle's 0.7 .. 1.5, at every zoom and screen size. The old
  `bank_res` (square root of view height / 1080, 0.8 .. 1.5) followed the drawn view, which the camera zoom shrinks.
  The count follows the world area shown (`Zoomed_View_Area`), without `View_Area`'s 0.15 floor when zoomed.
- Depth: the code is the world depth of the ground under the quad's centre (`Weather_Bank_Depth`). The shader follows
  that ground one depth unit per frame row (rows from `p.y / |dFdy(p.y)|`; bgfx negates `dFdy` on HLSL, so only its
  size is used) and multiplies by `smoothstep(-28, -4, stored - ground)`: a bank thins out where raised ground,
  cliffs, buildings, trees or units stand nearer than its ground. Before, Tiberium gas was tested against its
  centre's depth and cut along a frame row through every puff; the other banks were not tested at all.
- Edges: dropped only when the whole puff is off screen (`Cull_Pad`), eased in at spawn and out and in at the shroud
  over 0.8 s (`AtmoMote::Shown`, `Ease_Shown`), and every wisp (kinds 8 and 9) is 0 from 0.92 of its reach.
- Frame time at 3840x2160, CLIFFSIN, Tiberium gas at level 100, 3 alternating runs each: frame 7.86 ms / GPU 4.67 ms
  before, 7.56 / 4.64 after (medians; no measurable cost).

## Mutated moving light (mutated-1500, wave 1500; render only)

Owner: "amber green purple, maybe play with light filtering methods a bit and cloud overlays. I'd rather it feel like a
more dynamic environment visually than the green flat qualities it has currently." Code: `code/mutatedlook.h` (pure,
`tests/mutatedlook`), `ion.cpp` `Mutated_Seconds` and `Weather_Mutated_Light`, `gpupost.cpp` `GpuPost_Fx_Scene_Mutated`,
`fs_worldfx_scene.sc` `Mutant_Cloud` / `Mutant_Light` (uniform `u_fxMutant[12]`).

- Where: inside the existing atmosphere quad of the scene pass (kind 7, `Atmos`), after the split grade and before the
  fog veil, only while the environment is Mutated and the Weather option is not Off. No new pass or target. The soft
  shroud and the interface are drawn after it, so the shroud covers it and the interface never takes it.
- Fields on the ground plane (view px + map px, rows doubled), so they stay on the ground as the view scrolls: two
  value-noise cloud layers of 2100 and 780 px drifting at 14 and 27 px per game second times the atmosphere's wind scale
  and gust, the lower one veered 0.35 rad off the wind (`IonStormClass::Render_Wind` with the heading wander), and a
  1300 px toxic field at 5 px/s. Cloud edges are a smoothstep of half width 0.08 in noise density: no line anywhere.
- Light: amber multiply in the gaps, violet in the shade, a coloured rim at the cloud edges, green toxic patches weighted
  to darker tones, green middle tones; colours per day part (dawn, day, dusk, night) in `MutatedLook::Evaluate`.
- Over time: cover 0.32 .. 0.60 over about 55 s and the green bloom over about 38 s without events; spore bloom, Tiberium
  gas and haze, rain, crystal dust and ion charge change it (`mutatedlook.h`). Ion charge's violet flicker is off with
  Reduce flashes. A director's storm takes it away with the rest of the environment look (`State::StormKeep`).
- Clock: `Mutated_Seconds()` = `RenderInterp::Game_Seconds()` (fx-1284's world effects clock; wired in the 26.12.3
  release). The cloud offsets integrate on it, so the field stops
  while the game is paused, and holds still across a load or a jump of more than 2 s.
- Variants (`[Benchmark] MutatedLook`): 0 filtered light through the cloud field, 1 a split tone by light and shade in
  slow colour fields with little cloud shade, 2 denser darker cloud with light shafts (three taps toward the sun, light
  added in the air only on lit pixels). **2 is the default** (`MutatedLook::VARIANT_DEFAULT`): the owner's choice of
  2026-12-05 ("I kinda want v2.") after the pictures of all three; 0 and 1 stay selectable by the bench key for
  comparison.
- The Mutated profile row: haze 0.12 teal-green (was 0.22 green), desaturation 0.16 (0.34), dim 0.12 (0.26), amber
  highlight grade and violet shade grade, violet night tint.
- Cost at 3840x2160, zoom 1, FSGDI05, 6 alternating runs: GPU p50 5.82 ms (26.12.2) and 5.86 ms (branch), frame body p50
  7.38 and 7.36 ms (medians; other lanes' game runs were on the GPU at the same time). That covered v0. v2, the default,
  4 alternating runs each on a quiet machine (no other game running): GPU p50 4.13 ms (26.12.2) and 4.34 ms (v2),
  +0.21 ms; GPU mean 3.02 and 3.17 ms; frame body p50 5.53 and 5.72 ms, inside the run-to-run spread (5.25..6.10).
