---
title: Map generator symmetry and Abandoned War Factory compound
category: feature
release: 26.12.4
targets:
- type: system
  id: map-generation
  effect: changed
- type: key
  id: Symmetry
  effect: added
---

The random map generator now supports configurable layout symmetry
(`Off`, `180°`, and `4-Way`, defaulting to `180°` on 2- and 4-player maps)
via the new `[RandomMap] Symmetry=` setting, skirmish generator UI, and
Map Seed dialog. When enabled, logical terrain, water and ice regions, cell
heights and cliff boundaries, ramp and bridge plans, hill heights, LAT
cover, starting locations, Tiberium fields, veinholes, lights, urban and
rural areas, and tech structure orbits are mirrored before auto-tiling,
with `CalcRandomMapDigest` updated and `RMG_OUTPUT_REVISION` bumped to `4`.

Under Definitive rulesets that allow capturing `CAOLDWF`, the tech
structure planner now always reserves a slot for the Abandoned War Factory,
adds an Industrial-to-Standalone fallback so it still generates without
roads (`UrbanPresence=0`), lays a flat concrete pad under the factory and
its `+Y` exit apron while keeping the exit bay and 1-cell perimeter clear,
and builds a dual-theater neutral uncapturable storytelling compound
(`GAOLDCC1`/`4`/`5`/`6`, `ABAN*`, `CA00*`, weathered `GAWALL`/`GASAND` runs,
crates/drums/pallets, exit `TRACKS`, and `BURNT`/`CRATER` smudges).
