---
title: Support OLL War Factory build speed, front-door exit, and RMG rules
category: feature
release: 26.12.20
targets:
- type: system
  id: map-generation
  effect: changed
- type: key
  id: UnitBuildSpeedMultiplier
  effect: added
---

Buildings can now set `UnitBuildSpeedMultiplier=` (clamped to `[0.25, 4.0]`, combined house product clamped to `[0.5, 2.0]`) to scale vehicle production time while active and powered. Non-`WeaponsFactory` unit factories with `DoorAnim=` run `BANIM_PRODUCTION`, open and close their blast doors on vehicle rollout, and use front-edge `+Y` exit cells on `4x4` footprints. Dual-owner tech factories (`Owner=GDI,Nod`) satisfy only the capturing house's own side factory prerequisite (`GDIFACTORY`/`NODFACTORY`). Unclaimed neutral armed tech buildings stay passive in guard mode until captured. Unit factories with `GrantsVeterancy=` keep the generic tech capture voice line and their own Industrial factory role in random map generation rather than colliding with `CAARMR`. Random map generation generalizes unit-factory flat-ground clearance to the building's footprint and restricts `CAOLDWF`'s ruined compound walls to `CAOLDWF`.
