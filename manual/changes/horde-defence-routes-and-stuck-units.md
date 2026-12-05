---
title: Let Horde Defence units in only where they can move and clear stuck ones
category: fix
release: 26.12.1
targets:
- type: key
  id: StuckSeconds
  effect: changed
- type: system
  id: movement-and-terrain
  effect: changed
- type: format
  id: save-games
  effect: changed
---

Horde soldiers and vehicles enter only on ground their own movement type can cross and from which they can reach a player's base. Shore and other ground that rules.ini closes to them no longer counts as an entry. Vehicles enter on the row just inside the visible map, so none waits beyond the map edge or in the water. When units stand on every such cell, a vehicle waits for a later turn, and after the level's vehicle count of waits it is left out, so a crowded edge does not hold up the level.

A horde unit that has not moved 3 cells in `StuckSeconds` (now 40, was 90) while out of reach of its target is sent at the nearest player structure it can still reach. If it reaches none, it leaves and comes in again at the map edge, or by dropship when it was cut off from every base. If it is stuck again, it is removed, so it no longer holds up the level. Saves keep the new state; older saves still load.
