---
title: Make water voxel alternates configurable via WaterAlt
category: feature
release: 26.12.18
targets:
- type: key
  id: WaterAlt
  effect: added
- type: key
  id: WaterAlt
  scope: aircrafttype
  effect: added
- type: key
  id: WaterAlt
  scope: animtype
  effect: added
---

Object types accept `WaterAlt=` (default `yes` for `APC`, `no` otherwise). Water alternate models load into a separate `WaterVoxel` slot from `AuxVoxel`, so turreted units can carry both a turret and a water model. Body, turret, barrel, and water voxel pairs load independently so a missing optional part leaves a valid body intact. `NoSpawnAlt` remains deferred pending the reusable aircraft spawn lifecycle.
