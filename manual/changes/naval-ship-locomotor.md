---
title: Water-only naval Ship locomotor and Water movement zone
category: feature
release: 26.12.4
targets:
- type: enum
  id: MZoneType
  effect: changed
- type: key
  id: Locomotor
  effect: changed
- type: system
  id: movement-and-terrain
  effect: changed
- type: format
  id: save-games
  effect: changed
---

Adds the `Ship` naval locomotor (`CLSID_ShipLocomotion`, `{2BEA74E1-7CCA-11D3-BE14-00104B62A16C}`) and the `Water` (`MZONE_WATER`) movement zone so vessels can be defined in INI that strictly remain on open water cells. When a unit type specifies `Locomotor={2BEA74E1-7CCA-11D3-BE14-00104B62A16C}`, omitted `SpeedType=` and `MovementZone=` keys default to `Float` and `Water`. Vessels using the Ship locomotor or `Float` + `Water` navigate smoothly cell by cell, spawn surface wakes on water, route and pass cleanly beneath intact bridges over water without climbing onto bridge decks, refuse non-water land/beach/road/ice cells, avoid sinking when adjacent ice breaks, and exit `WaterBound` war factories onto water cells from `ExitList`. Saves bump to `0x000243` to persist all eleven `Zones` layers, while older saves load ten layers and reconstruct `MZONE_WATER` from `CellZones` and `ZoneConnections`.
