---
title: Let the Attack Cycle drop down cliffs and the Cyborg Reaper leap up and down them
category: feature
release: 26.12.2
targets:
- type: key
  id: CliffLeap
  effect: added
- type: key
  id: CliffLeapUp
  effect: added
- type: key
  id: CliffLeapLevels
  effect: added
- type: format
  id: save-games
  effect: changed
---

A vehicle type on the Drive locomotor with `CliffLeap=down` jumps down a cliff on its way when that is the shorter
route; with `CliffLeap=both` (or `CliffLeap=yes`) it also leaps up. `CliffLeapUp=no` turns `yes` into `down`.
`CliffLeapLevels=` sets the highest cliff it leaps, 2 to 8 height levels (default 4). A leap lands without damage
and raises a dust ring. A drop-only vehicle at the foot of a cliff does not count the top as reachable, so an order
up the cliff sends it to the nearest reachable cell instead. The Definitive rules give the Nod Attack Cycle
`CliffLeap=down` and the Cyborg Reaper `CliffLeap=both`. Every other unit keeps its routes. Saves carry the keys
and a leap in progress.
