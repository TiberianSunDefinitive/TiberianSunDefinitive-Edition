---
title: Tokyo Blue-Zone core rendering, urban RMG, civilian crowds, and audio
category: feature
release: 26.12.20
targets:
- type: key
  id: NeonFlicker
  effect: added
- type: key
  id: ScreenNoise
  effect: added
- type: key
  id: WeatherForecast
  effect: added
- type: system
  id: gpu-world-view
  effect: changed
- type: system
  id: map-generation
  effect: changed
- type: system
  id: audio-options
  effect: changed
---

# Tokyo Blue-Zone Core Systems (`tokyo-core-9301`)

Implements the five unbuilt Tokyo Blue-Zone subsystems across rendering, map generation, civilian simulation, urban ambience/audio, and cross-lane integration auditing. All work is isolated on branch `tokyo-core-9301` (branched from `modernization` `50035c0a2`), with companion tools under `F:/SUN-DEV/modernization/tools/tokyo_core/` and staged assets under `F:/SUN-DEV/dist/_build/tokyo_core/`.

## 1. True-Color Neon Emissive & Colored Point-Light Spill
- **`code/tc32/tc32.hpp`, `code/tc32/tc_registry.{hpp,cpp}`**: Added `FF_NEON = 1u << 7` and `FL_ANY_NEON = 1u << 5` plus registry flag `bool neon`.
- **`code/gpumaterial.h`, `code/gpusprite.cpp`, `code/shaders/fs_gpusprite.sc`**: Added `EM_NEON = 8.0f`, `GpuWindowLook::NEON_CHROMA[2]`, `NEON_LIFT`, and `Neon_Share()`. Updated `fs_gpusprite.sc` to decode `tc_neon` and preserve true chroma on saturated emissive pixels (magenta/cyan/crimson neon signage) instead of flattening them to warm yellow `GpuWindowLook::RGB`, leaving achromatic dark glass unchanged for PNW/Temperate. Recompiled `fs_gpusprite.sc` via `shaderc.exe` to DXBC, DXIL, and SPIR-V (synced into gitignored `code/shaders/generated/`).
- **`code/structlights.{h,cpp}`**: Added `Structure_Pane_Classify_Texel` and `MAX_NEON_GLOW_LAMPS = 10` colored spill light clusters.
- **`tests/neonlight/`**: Added unit tests covering neon classification, chroma preservation, and colored spill lamps.

## 2. Inverted Urban RMG (`RMGCity`) & Minimal `THEATER_TOKYO` Alignment
- **Minimal theater/biome/`AllowBuilding` alignment**: Aligned `THEATER_TOKYO`, `BIOME_TOKYO`, `ENV_TOKYO`, `TibGrowthScale`, and `IsometricTileTypeClass::IsAllowBuilding` (`SaveStamps::Tile_Allow_Building = 0x00026C`) across `code/theater.hh`, `code/_theater.cpp`, `code/theatertraits.h`, `code/atmosphere.h` (3-event placeholder row matching `tokyo-weather-lut`), `code/mapgen.{h,cpp}`, `code/language/language.{h,rc}`, `code/shellsetup.cpp`, `code/scenario.cpp`, `code/isotype.{h,cpp}`, `code/cell.cpp`, `code/latgensets.{h,cpp}`, `code/gputerrain.cpp`, and `code/saveload.cpp`.
- **`code/rmgcity.{h,cpp}`**: Deterministic inverted urban generator that preserves symmetric Autumn Park start pockets (`>= 110` buildable cells per start), grassy *kasenjiki* riverbank strips, orthogonal 2-cell arterial boulevards + 1-cell cross streets, and `AllowBuilding=no` urban pavement. Supports `None`, `Rot180`, and `FourWay` symmetry with rotated facings, ward zoning (`CORE`/`MID`/`CIVIC`/`PARK`/`RIVER`/`MICRO`/`TECH`/`CORNER`), per-map palette subsetting, `ALIKE_ROOM >= 5` enforced both across and within symmetric orbits, and optional `ValidMask` for isometric diamond maps (`Map.In_Radar(Cell(x, y))` scan + tight bounding box).
- **`modernization/tools/tokyo_core/gen_city_rmg.py`**: Generated `dist/_build/tokyo_core/TOKYO_CITY_RMG.INI` (280 entries across 80 unique building kinds, read-only from `dist/_build/tokyo/TOKYO_ALL_BUILDINGS.INI`).
- **`tests/rmgcity/`**: Verifies determinism, park guarantee, BFS connectivity, zero overlap, `ALIKE_ROOM >= 5`, exact symmetry + rotated facings (`None`, `Rot180`, `FourWay`), and isometric diamond `ValidMask` coverage (`Verify_Diamond_Map`).
- **`tests/atmosphere/atmosphere_test.cpp`**: Updated `Test_Moonlight` check to exclude `ENV_TOKYO` alongside `ENV_PACIFICNW` (matching `tokyo-weather-lut` commit `4b3548aa2`).

## 3. Tier 2 Deterministic Urban Civilian AI (`SimCrowd`)
- **`code/simcrowd.{h,cpp}`**: Fixed-pool 220-agent pedestrian simulation (~48 B/agent) with zero `CellClass::Occupy_Down()` calls, `8x8` spatial buckets, multi-source BFS shelter distance field, isolated `LocalRng` xorshift32, `Apply_Blast`, `Apply_Crush`, `Stabilize_Near`, `Query_Dispatch_Targets` (Wounded/Fire/Cordon), `TacticalRect` clipping + `Map.Is_Shrouded_Apparent` gating, autumn coat / rain umbrella visuals, and bit-exact `Write_Bytes`/`Read_Bytes` serialization (`SaveStamps::Sim_Crowd = 0x00026D`).
- **Engine hooks**: Wired thin hooks into `code/logic.cpp`, `code/combat.cpp` (`Explosion_Damage`), `code/unit.cpp` (`Overrun_Square`), `code/tactical.cpp`, and `code/saveload.cpp`.
- **`tests/simcrowd/`**: Covers pool invariants, BFS shelter routing, blast/crush/stabilize/dispatch hooks, shroud gating, serialization round-trip, and 200-agent perf benchmark.

## 4. Tokyo Urban Soundscape, Concrete Surfaces & Audio Pack
- **`code/envsound.h`, `code/ambience.cpp`**: Added `KIND_URBAN` (`URBAN_WEIGHT = 1.5f`) and `KIND_SHRINE` (`SHRINE_WEIGHT = 4.0f`) in `FAMILY_BIOME`, `Env_UrbanDay`/`Env_UrbanNight`/`Env_NeonHum`/`Env_Shrine` day-night crossfading, and `SURF_CONCRETE` on paved `!IsAllowBuilding` tiles for `THEATER_TOKYO` while keeping buildable parks and riverbanks `SURF_GRASS`.
- **`modernization/tools/tokyo_core/build_tokyo_audio.py`**: CPU-synthesized 8 verified 16-bit 44.1 kHz mono WAVs in `dist/_build/tokyo_core/audio/` (`tky_urban_day.wav`, `tky_urban_night.wav`, `tky_neon_hum.wav`, `tky_rain_asphalt.wav`, `tky_autumn_wind.wav`, `tky_shrine_bell.wav`, `tky_crosswalk.wav`, `tky_harbor_horn.wav`) plus `dist/_build/tokyo_core/SPATIAL_TOKYO.INI`.
- **`tests/envsound/envsoundtest.cpp`**: Extended with Tokyo urban/shrine ambience checks.

## 5. Cross-Lane ID Collision Audit & `tokyo-join` Merge Notes
- **`modernization/tools/tokyo_core/audit_tokyo_ecosystem.py`**: Read-only scanner outputting `dist/_build/tokyo_core/tokyo_ecosystem_audit.{json,md}`. Splits real conflicts from benign exact-name re-exports:
  - **112 real INI ID conflicts**: `[BuildingTypes]` **28** (`tokyo_buildings` vs `tokyo_monorail` `1298..1325`), `[Animations]` **14** (`tokyo_anims` vs `tokyo_monorail` `932..945`), `[TerrainTypes]` **70** (`tokyo_flora` vs `tokyo_terrain` 54 IDs at `800..815, 820..857`; `tokyo_monorail` vs `tokyo_street` 16 IDs at `860..875`).
  - **124 benign same-name re-exports**: `TOKYO_FLORA_RULES.INI` re-exporting `JAPAN_FLORA_RULES.INI` (`1500..1559`, 60 IDs) and `JAPAN_AGRI_RULES.INI` (`1600..1663`, 64 IDs).
  - `[OverlayTypes]`: **0**, `[VehicleTypes]`: **0** (proactively relocate incoming Kei vehicles to `128..137` away from monorail `120..127`).
  - Note: `TOKYO_PORT_BUILDINGS.INI` currently contains 46 entries (`1330..1375`), so `tokyo-join` should keep `1330..1375` reserved (4 slots of headroom remain before `tokyo_airport` at `1380`).
- **`SaveStamps` merge note**: `[japan]` (uncommitted in `OpenTS-src`) uses `Leave_Rubble = 0x00026C`, while this branch uses `Tile_Allow_Building = 0x00026C` and `Sim_Crowd = 0x00026D`. During `tokyo-join`, renumber all three sequentially (`0x00026C` / `0x00026D` / `0x00026E`) and update `SaveStamps::Newest` accordingly.
- **Full `tokyo-weather-lut` merge note**: `code/atmosphere.h` carries a minimal 3-event `ENV_TOKYO` placeholder row; replace with commit `4b3548aa2`'s full autumn weather/LUT suite during `tokyo-join`.

## 6. Stronger Diorama-Faithful Rain & Wet-City Reflections (`RainLook`)
- **`code/rainlook.h`**: Pure presentation look profiles for Tokyo wet-city rain (`Pave_Look`, `Reflect_Look`, `Water_Rings`, `Rain_Streaks`) plus CPU mirrors (`Neon_Reflect_Factor`, `Point_Pave_Glare_Factor`). Non-Tokyo theatres retain baseline `GpuSurfaceLook` darkening/sheen/puddle/water-ring constants unchanged.
- **Wet asphalt & canal shaders (`code/shaders/fs_gputerrain.sc`, `fs_waterfx.sc`, `fs_worldlight.sc`, `code/gputerrain.{h,cpp}`, `code/gpulight.{h,cpp}`, `code/tactical.cpp`)**:
  - Tagged flat non-water, non-dirt, non-cliff `!IsAllowBuilding` tiles on `THEATER_TOKYO` as paved (`proadc`, `PXWLK`/`PXNRW` crosswalks, concrete harbour wharves, plazas) so 100% of urban tarmac receives wet darkening, puddles, and reflections.
  - Deepened Tokyo wet asphalt (`Darken = 0.26`, `Sheen = 0.28`, `RainSheen = 0.10`) and added live `Wc_Still_Rings` raindrop ripple glints via unused `u_pave[2].z`, gated by `min(light_val, 1.0)`.
  - Expanded Tokyo wet-pavement planar reflections (`PaveShare = 0.56`, `ShortReach = 168 px`), added live `Wc_Still_Rings` ripple distortion via unused `u_wfRefl6.z`, and added chroma-gated Fresnel neon punch (`u_wfRefl6.w`) so vivid neon signs & storefronts reflect brightly across rain-slicked avenues and dark canals (bypassing the daytime bright-cliff clamp) without turning matte concrete chrome.
  - Added camera-facing elongated wet-asphalt specular glare for `POINT` lights (`GPU_LIGHT_LAMP` neon spill lights and `GPU_LIGHT_PANEL` streetlamps) via unused `u_wlPuddle.w`, plus tighter/denser Tokyo canal raindrop rings (`RING_CELL = 19 px`, `RING_DENSITY = 0.80`, `Slope = 1.35`).
  - Recompiled all 13 modified fragment shader variants (`fs_gputerrain*`, `fs_waterfx*`, `fs_worldlight*`) across DXBC (`s_5_0`), DXIL (`s_6_0`), and SPIR-V with `--Werror`.
- **Rain streaks, splashes & atmospheric wetness (`code/ion.cpp`)**:
  - Fixed night rain streak collapse (restored proper head alpha `0.42..0.64` / `0.48..0.76` Tokyo, raised density to `5200` / `6800` drops at 4K, raised night urban backlight luminance floor to `0.46`, lengthened wind-slanted streaks).
  - Upgraded atmospheric `STYLE_RAIN` impacts to spawn real expanding concentric splashes into `_WeatherSplashes` / `_SplashRing` (instead of 1-frame flashes), ran `_SplashRing` unconditionally when active, added double concentric water rings, lowered hard-surface rain spray mist threshold (`precip > 0.42`), and lifted atmospheric rain wetness ramp (`min(wi.Rain * 1.20, 1.0)` on Tokyo).
- **`tests/rainlook/`** & **`dist/_build/tokyo_core/tokyo_rain_audit.md`**: Added unit tests covering baseline theatre invariance, Tokyo wet-city profiles, night rain visibility, Fresnel neon reflection selectivity, and point-light wet glare geometry, alongside the full gap audit matrix.

## 7. Giant-Map Macro-Zoning, Park Bases, Walled Tiberium Compounds & OLL/Silo/Offshore-Rig Economy
- **`code/rmgcity.{h,cpp}`**:
  - **Giant-map macro-zoning & civilian building budget cap**: Scales cleanly across OpenTS's fixed-side Giant tiers (`Huge 230x230`, `Gigantic 350x350`, `Colossal 480x480`) via `Target_Max_Placements` (`640..1800` neutral buildings), shuffled canonical corner-first anchors (even 4-quadrant distribution without top-left exhaustion), 2-cell ward-dividing expressways every 3rd street interval, secondary Yamanote commercial skyline sub-centers, and symmetric `5x5` building-free `PlazaMask` tech squares for `GAOLLW` / `CAMACH` / `CAHOSP`.
  - **Spacious Park Base-Building Sections**: Scales Start Parks (`Target_Start_Park_Cells`: `110..150` Classic -> `220` Huge -> `270` Gigantic -> `320` Colossal), carves an unbroken Grand Central Park when clear of start rings, and scales Contested District Parks (`Target_District_Park_Orbits`: `1` Classic -> `2` Huge -> `3` Gigantic -> `5` Colossal, `r = 6..9`) docked by arterial avenues while keeping urban asphalt `AllowBuilding=no`.
  - **Walled Blue-Zone Tiberium Containment Compounds**: Encases symmetric Green Riparius and Blue Vinifera fields in building-free and road-free `ContainmentMask` remediation yards ringed by `GAWALL` concrete perimeter walls (`WallMask`), punches `2..3` wide (`3..4` cell) harvester access gates (`GateMask`) facing nearby Parks and avenues with automatic road connector spurs, reserves `SiloApronMask` clear tech pads beside/inside every compound, and guards `StartsConnected` via BFS.
- **`code/rmgtech.h`, `code/mapgen.cpp`**:
  - **Tokyo OLL & Civilian Silo Urban Quotas**: Added `urban_containment_pad` support to `RMGTech::Fits_Setting(Setting::Tiberium)` (fed by `RMG_Is_Tokyo_Silo_Pad_Cell`) so `CASILO*` and `CAOSLO*` spawn on containment pads despite downtown towers across the street; allowed flat urban pavement (`Is_Tile_Pavement` / `Is_Tile_Misc_Pavement`) while excluding `RMG_Is_Tokyo_Park_Cell` so tech buildings never steal player Park base lawns; added `Plan_Tokyo_Slots`, `Tokyo_Total_Budget`, `Tokyo_Role_Cap`, `Effective_Role_Spacing` (`18` cells for silos/rigs), and `Effective_Settlement_Cap` front-loading `CAOSLO*` -> `CASILO*` -> `GAOLLW` -> `CAPLAT*` -> `CAMACH`.
  - **Substantial-Water Offshore OLL Rigs (`CAPLAT*`)**: Added 4-connected `Compute_Water_Basin_Sizes` and `Is_Substantial_Water_Site` (`>= 120` contiguous water cells, `>= 6x8` local orthogonal span) rejecting narrow urban canals and small park ponds, plus open-bay (`>= 260` water cells) amphibious rig eligibility with 1-cell clear water moats on `BIOME_TOKYO`.
- **`tests/rmgcity/`, `tests/rmgtech/`**: Added deterministic unit tests covering `Rot180`/`FourWay` walled Tiberium compounds, harvester gate BFS reachability, `Huge`/`Gigantic`/`Colossal` macro-zoning & 4-quadrant distribution, substantial-water vs. canal/pond rig filtering, containment-pad `Fits_Setting`, and Tokyo OLL/Silo/Rig slot prioritization.

## 8. Multi-Tier `NRD2`/`NRD1` Road Tiling, Railway/Airport/Harbor Reserves, Tokyo Electrified Catenary & LHT Streetscaping
- **`code/rmgcity.{h,cpp}`, `code/mapgen.cpp`**:
  - **Multi-tier `NRD2` + `NRD1` road composition (`RoadTiles`)**: Replaced legacy `PavedRoads` subtile-0 avenue stamping with exact multi-cell `FURTHER_WIDE_ROADS` (`NRD2` `2x2` junctions `Piece 2..14`, `1x2` EW straights `Piece 0`, `2x1` NS straights `Piece 1`) and `FURTHER_NARROW_ROADS` (`NRD1` `1x1` `Piece 0..14`) stamps, guaranteeing zero torn multi-cell subtiles and exact `Rot180`/`FourWay` piece rotation.
  - **Cross-lane RMG reserves (`RailReserveMask`, `HarborReserveMask`, `AirportMask`)**: Ran `RMG_Plan_Rail_Corridor` before `RMG_Generate_Tokyo_City` on `BIOME_TOKYO` and passed `RailMask` into `RMGCity` so a 5-cell `LAND_CLEAR` railway right-of-way stays free of buildings, `GAWALL`, and `PaveTile` with strictly orthogonal straight road crossings; widened coastal waterfront reserves to 6 building-free `LAND_CLEAR` cells along substantial water bodies (`>= 120` cells) for `RMG_Lay_Harbors`; reserved a symmetric `36x28` (`28x20` pad + 4-cell building clearance) `LAND_CLEAR` regional airport pad (`AirportMask`) with an `NRD1` road connector spur for `RMG_Lay_Airports`; and excluded `RMG_Is_Tokyo_Reserved_Cell` + `RMG_Is_Planned_Rail` from `Generate_Tech_Structures`.
- **`code/rmgrails.{h,cpp}`**:
  - Enabled `THEATER_TOKYO` in `Is_Rail_Eligible` and `Is_Rail_Tunnel_Set_Loaded`.
  - Fixed 2-lane `NRD2` grade crossings in both `Is_Straight_Crossing_Road` (returning directly from `RMGRoads::Find_Road` on non-slope straight `NRD2`/`NRD1` pieces) and `RMGRails::Plan_Path` (allowing the immediate second lane of a 2-cell orthogonal road while still rejecting 3-cell road blobs).
  - Added palindrome-symmetric `Plan_Tokyo_Rail_Electrification` placing overhead `occ=0` catenary masts & portal gantries (`JPRC01`/`JPRC03` on EW `Piece 4`, `JPRC01B`/`JPRC03B` on NS `Piece 3`) directly on straight flat track `>= 2` cells from crossings/curves/portals, plus LHT wayside 3-aspect LED railway signals (`JPRC05`/`JPRC05B`) 2 cells ahead of crossings and portals.
- **`code/rmgroadside.{h,cpp}`**:
  - Treated `PaveTile` / `MiscPaveTile` / `ClearToPaveLat` on `THEATER_TOKYO` as urban sidewalk/plaza verges (`IsRoad = false`, `IsFree = true`) rather than road carriageways, and narrowed the `[-1..1]` building clearance ring on `THEATER_TOKYO` to `Occupy_List(true)` for regular buildings (retaining `[-1..1]` on bridge repair huts and unit factories) so 1-cell urban sidewalks host lamps, signals, vending machines, and signage without blocking paths (`Is_Way_Left`).
  - Added `RoadTier`, `ControlKind`, and `Classify_Junction_Control` (API-matched to `tokyo-urban-join` `d9ae224b5`) with Japanese LHT approach curb placement and dual naming resolution (`TKYSIGN01..04` / `TKYSIG01..08`, `TKYSTOP01..04` / `TKYSGN01..02`, `TKYPED01..04` / `TKYSIG09..12`, `TKYXNG01..04` / `JPSB61..62R`).
  - Added `Max_Things` (`420..1600` on Tokyo, strictly `260` elsewhere) and `Max_Lamps` (`96..320` on Tokyo, strictly `24` elsewhere) via `RMGSize::Scaled`.
- **`tests/rmgcity/`, `tests/rmgrails/`, `tests/rmgroadside/`**: Added unit tests covering `NRD2`/`NRD1` multi-cell subtile integrity & symmetry rotation, rail/harbor/airport reserves, 2-lane `NRD2` rail grade crossings, palindrome `JPRC*` electrification symmetry, `Classify_Junction_Control`, and Tokyo Giant-map roadside budget scaling.

## Verification
- `Game.exe` (`build-x64/bin/Release/Game.exe`): compiled and linked with 0 errors.
- `shaderc.exe`: `fs_gpusprite.sc` plus all 13 modified rain/wet-city fragment shader variants (`fs_gputerrain*`, `fs_waterfx*`, `fs_worldlight*` — 39 DXBC/DXIL/SPIR-V outputs) compiled cleanly with `--Werror`.
- Full CTest suite: **578/578 passed (100%)** (`CTEST_EXIT=0`, incl. `rmgcity`, `rmgrails`, `rmgroadside`, `rmgtech`, `rainlook`, `neonlight`, `simcrowd`, `envsound`, `atmosphere`, `waterglint`, `weathercap`, `rainpool`, `weathersurface`).
