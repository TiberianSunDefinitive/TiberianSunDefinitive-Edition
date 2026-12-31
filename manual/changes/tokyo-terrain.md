---
title: Add Tokyo theater terrain traits, per-tileset AllowBuilding, and TKYLAMP arms
category: feature
release: 26.12.20
targets:
- type: key
  id: AllowBuilding
  effect: added
- type: system
  id: map-generation
  effect: changed
- type: system
  id: rendering
  effect: changed
- type: system
  id: movement-and-terrain
  effect: changed
---

Adds `THEATER_TOKYO` (`TOKYO` / `ISOTKY` / `TKY`) backed by `THEATER_TEMPERATE` with clean slate-cobalt water tints, `IsVeinholes = false`, `IsTileDigest = true`, `IsNightLamps = true`, and `TibGrowthScale = 0.0f` so ground Tiberium moss does not creep across Blue-Zone terrain. Existing theaters keep `TibGrowthScale = 1.0f`.

Adds the optional `[TileSetNNNN]` key `AllowBuilding=yes|no` (default `yes`, save stamp `0x00026C`), enforced in `CellClass::Is_Set_Closed_To_Building()` so urban roads, sidewalks, plazas, and crosswalks can stay passable while reserving base construction for parks and riverbanks.

Extends `TerrainLight::Lamp_Arm()` to recognize `TKYLAMP01..16` alongside `PNWLAMP01..16`.
