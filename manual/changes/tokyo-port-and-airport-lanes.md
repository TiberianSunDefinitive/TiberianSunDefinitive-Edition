---
title: Add Tokyo Blue-Zone metropolitan port and airport RMG styles
category: feature
release: 26.12.20
targets:
- type: format
  id: theater-control
  effect: changed
- type: enum
  id: BSizeType
  effect: changed
- type: system
  id: map-generation
  effect: changed
---

Both `[Airports]` and `[Harbors]` in a theater control file now accept `Style = Tokyo` alongside their default `Regional` / `Coastal` profiles.

- Under `[Airports] Style = Tokyo`, random maps generate full metropolitan Haneda-scale international airport hubs (`28x20` municipal hub, `24x17` cargo/commuter hub, `24x17` GDI quarantine airbase) featuring full-length parallel taxiways, staggered rapid-exit runway connectors, dual international concourses with four telescopic glass jetbridges, wide-body MRO and maintenance hangars, automated air-cargo hubs, multi-level transit skybridge decks, cogen power/chiller plants, bulk aviation fuel depots, jet-blast deflectors, high-mast apron floodlights, ILS localizer arrays, Doppler VOR/DME navigation stations, and 12 GDI-inspired futuristic parked aircraft stands (`TKAJET1X/Y` Blue-Zone wide-body ducted-fan liner, `TKAKDK1X/Y` civilian Kodiak quad-vectored freighter, `TKACRY1X/Y` civil Carryall twin-boom ISO lifter, `TKACOM1X/Y` Orca regional commuter shuttle, `TKASST1X/Y` faceted blended-wing SST, and `TKASAR1X/Y` Tokyo Bay Coast Guard SAR Orca VTOL) while maintaining symmetric two-way/four-way twins and an open two-cell perimeter ring. All 36 Tokyo Airport building variants and all 50 airside prop and parked-aircraft types are verified against the blueprint geometry, occupation bits, and four-way symmetry transforms.
- Under `[Harbors] Style = Tokyo`, `RMGHarbor` expands its table capacity to `128` entries, adds metropolitan berth place tags (`gantry`, `terminal`, `silo`, `gate`, `power`, `yard`, `landmark`), and lays deepwater Tokyo Bay super-ports (up to 12-cell dual-pier container wharves and 10-cell commercial/ferry hubs with two-tier backland districts for `3x5`/`5x3` STS and `4x3`/`3x4` RMG gantries, bulk grain/LNG silos, automated OCR customs gatehouses, shore-power/desalination plants, water-bus terminals, port VTS towers, slender `7x2`/`5x2`/`4x1` maritime vessels, and tetrapod breakwaters). Verified across the full 80-item Tokyo Port `[Harbors]` catalog (`Style=Tokyo`, `Cannery=tkpcnt`).
- Adds `TerrainLight::Is_High_Mast_Flood()` (`TKPFLG01` Tokyo Port container-yard and `TKAFLG01` Tokyo Airport apron high-mast LED floodlight towers) and `NightLampLook` directional floodlight constants (`MAST_ROWS`, `MAST_GAIN`, `MAST_START`, `MAST_BEAM_W0`, `MAST_BEAM_SPREAD`, `MAST_REACH_SCALE`, `MAST_BLOOM_CORE`, `MAST_BLOOM_HALO`, `MAST_BLOOM_SCALE`), wired into `Gpu_Light_Terrain_Lamps()` to project directional shadow-casting forward floodlight beams (`GPU_LIGHT_POOL | GPU_LIGHT_SHADOW`) with compact masthead flares without altering `TerrainLight::Lamp_Arm()`.
- Adds `HdTerrain::THING_MAX_1X = 1024` for `glow_things*.hdp` sprite night-light packs (`GpuTerrain_Read_Light_Of_Things` / `MotionMap::Pack::Append`) so wide maritime vessels (`544x360` Panamax container ship) and tall gantries (`512x416`) load cleanly while keeping terrain tile-atlas packs capped at `508` 1x pixels.
- Appends symmetric maritime foundation sizes (`4x1`, `5x2`, `6x2`, `7x2`, `2x7`) after `BSIZE_24` in `BSizeType` without altering any existing savegame enum values.
- Fixes 4x HD `.TC32` coordinate scaling and colored neon sign tint preservation in `Structure_Pane_Lamps()`, and adds true-RGB `.TC32` emissive lamp extraction for `ActiveAnim` overlays (`Structure_Lamps`) so neon signage, tickers, rotating beacons, and strobes cast localized colored GPU lights onto their facades and immediate aprons/quays.
- Theaters that omit `Style` retain bit-identical `Regional` airport and `Coastal` harbor placement.
