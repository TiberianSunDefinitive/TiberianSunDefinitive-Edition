---
title: Attack Horde Defence bases no map edge reaches on foot by air
category: feature
release: 0.2.6
targets:
- type: system
  id: aircraft-operations
  effect: changed
- type: system
  id: movement-and-terrain
  effect: changed
- type: format
  id: save-games
  effect: changed
---

In Horde Defence the horde now walks over standing bridges, and a base that no map edge reaches on foot, such as one on an island or behind a blown bridge, is attacked by air instead of being left alone. Its share of each level arrives in dropships that fly in from off the map, land 6 to 12 cells from its Construction Yard, unload eight soldiers and leave; a dropship shot down kills the soldiers aboard. Once a level brings flying infantry, a quarter of that share comes as flyers from the nearest edge, and all of it does when no ship can land. The landing area is revealed and pinged at the level's warning. How each base is reached is worked out again before every level, so blowing or repairing a bridge changes it, and soldiers stranded by a fallen bridge come back by dropship.

The values are `DropMinCells=`, `DropMaxCells=`, `DropSeconds=`, `DropGroup=`, `DropShip=` and `AirFlyerPercent=` in `[HordeDefence]` of `HORDE.INI`.
