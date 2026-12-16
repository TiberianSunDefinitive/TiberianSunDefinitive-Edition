---
title: Let the computer finish a Component Tower built onto its own wall
category: fix
release: 26.12.17
targets:
- type: key
  id: WallTower
  effect: changed
---

When a computer house placed a Component Tower onto a segment of its own wall, the wall stayed under the tower, and the tower's weapon could then never be installed: the house kept building bare towers along the wall instead. A GDI Urbanist, which always walls its base, met this, as did any computer house that builds walls under `AIBuildsWalls=yes`. The wall segment now makes way for the tower, as it does for a player, and a tower already standing on a wall in a saved game can take its weapon. The same applies to a gate the computer places onto its own wall.

A computer house's walls are still never sold. Builds on either side of this change place computer bases differently and desynchronize in a network game with a computer player that builds walls.
