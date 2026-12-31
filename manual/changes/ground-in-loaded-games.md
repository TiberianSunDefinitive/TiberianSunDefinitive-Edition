---
title: Units find the right ground in a loaded game
category: fix
release: 26.12.20
targets:
- type: system
  id: movement-and-terrain
  effect: changed
---

After a saved game was loaded, the game took every cell for open ground until something changed there. A gap shot into a wall could stay closed to units, route searches could lead towards cliffs and water, and structures could be told to undeploy or to rally where the ground does not allow it. Loading now restores what each cell lets through. A gap that stayed closed in an earlier version opens when that game is loaded. This changes the simulation after such a load.
