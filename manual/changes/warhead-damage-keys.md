---
title: Add warhead damage modifier keys
category: feature
release: 0.2.40
targets:
- type: key
  id: MinDamage
  scope: warheadtype
  effect: added
- type: key
  id: InfantryModifier
  scope: warheadtype
  effect: added
- type: key
  id: VehicleModifier
  scope: warheadtype
  effect: added
- type: key
  id: AircraftModifier
  scope: warheadtype
  effect: added
- type: key
  id: BuildingModifier
  scope: warheadtype
  effect: added
- type: key
  id: TerrainModifier
  scope: warheadtype
  effect: added
- type: key
  id: AffectsAllies
  scope: warheadtype
  effect: added
- type: key
  id: WallAbsoluteDestroyer
  scope: warheadtype
  effect: added
---

A warhead can now set `MinDamage=` (the least damage of a close hit, replacing `[CombatDamage] MinDamage=` for that warhead), `InfantryModifier=`, `VehicleModifier=`, `AircraftModifier=`, `BuildingModifier=` and `TerrainModifier=` (percentages or fractions applied after armor and distance), `AffectsAllies=no` (the blast spares objects of the firer's side and its allies) and `WallAbsoluteDestroyer=yes` (a wall the warhead can damage is destroyed outright). Unset keys leave damage exactly as before. Saves made before this version load with every key unset.
