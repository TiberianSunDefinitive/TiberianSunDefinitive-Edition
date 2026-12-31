---
title: Harvesters come round in front of the refinery and back in
category: balance
release: 26.12.21
targets:
- type: key
  id: VehiclesBackOut
  effect: changed
- type: system
  id: movement-and-terrain
  effect: changed
---

Under the Definitive rules, a harvester or weed eater no longer drives nose first onto the pad to turn on the spot inside the dock. It comes round one or two cells in front of the building and backs in along a straight line, at `ReverseSpeed`, and stops within the last cell. Calculated over all directions, docking takes less than a second longer on average. Where a wall, a cliff, the map edge or another object leaves no room, it docks as before. `VehiclesBackOut=no` restores the old way everywhere. This changes the simulation under the Definitive rules; saved games load as before.
