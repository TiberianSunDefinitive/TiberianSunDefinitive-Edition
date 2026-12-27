---
title: Add Tech Mech Bay, OLL tech flags, dynamic silo fill, and factory door sync
category: feature
release: 26.12.20
targets:
- type: system
  id: map-generation
  effect: changed
---

The Tech Mech Bay (`CAMACH`) now supersedes the `CITY19` and `ABAN16` gas-station placeholders in random map generation whenever `CAMACH` theater art is present (keeping `CITY19` and `ABAN16` functional on legacy maps). Tech building flags now display on `TechBuilding=yes` structures with `TechLevel=-1` even when they list faction `Owner=` entries (such as `GAOLLW`). Non-remappable terrain-palette `SiloDamage=yes` silos (such as `CAOSLO*`) now animate their fill stages and GPU glow without applying unit-palette green-to-blue crystal remapping. Service depot repair animations now end `BANIM_SPECIAL_ONE` on stop and restore `BANIM_ACTIVE_ONE` only after `BANIM_SPECIAL_THREE` finishes retracting. Non-`WeaponsFactory` unit factories with `DoorAnim=` now open their doors before spawning exiting vehicles and hold them open while vehicles clear the threshold cells.
