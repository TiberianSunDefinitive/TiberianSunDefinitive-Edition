---
title: Static continuous railways on Pacific Northwest and Winter random maps
category: feature
release: 26.12.20
targets:
- type: system
  id: map-generation
  effect: changed
---

Medium and larger Definitive random maps in Pacific Northwest and Winter (Taiga and Tundra) now generate a static continuous railway corridor on about 70% of maps where a clean route fits. Classic, WDT, Temperate, Desert, Mutated, and Small maps are unchanged, and no trains are spawned.

Each railway is either one border-to-border mainline extending past the playable edge or one closed symmetric loop (with symmetric pairs on 180-degree or 4-way maps when a single centerline or loop does not fit). Tracks use `TRACKS01..12` with `+/-45` degree curves separated by at least two straight cells, stay at least 16 cells from player starts, avoid Tiberium fields and towns, never lie on water or ice (a frozen lake or river is crossed straight on a bridge or not at all), keep at least two non-rail cells between non-consecutive track runs, and cross straight roads only at orthogonal grade crossings.

Along cardinal obstacles, corridors upgrade non-sole 1-level ramps to `MonorailSlopes` (`Tslope01..04`) without stacking track overlays on top, span 4-level gorges with 1-track `NarrowHigh` steel truss rail bridges (Set 102 tiles `30..35`), cross 4-level water channels with `TrainBridgeSet` bridges and repair huts, and bore straight 1-lane concrete or stone rail tunnels (Sets `117/118`) through Pacific Northwest cliffs. Roadside props skip rail cells and grade-crossing margins, and cliff slopes, steps, and landslides keep clear of rail tunnel mouths and `MonorailSlopes`.
