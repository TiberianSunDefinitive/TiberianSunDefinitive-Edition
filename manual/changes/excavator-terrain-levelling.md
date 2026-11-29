---
title: Let the excavator level the ground
category: feature
release: 0.2.0
targets:
- type: key
  id: LevelsTerrain
  effect: added
- type: key
  id: LevelRate
  effect: added
- type: key
  id: LevelAnim
  effect: added
- type: key
  id: LevelCharges
  effect: added
- type: key
  id: LevelCooldown
  effect: added
- type: format
  id: save-games
  effect: changed
---

A vehicle type with `LevelsTerrain=yes` accepts the deploy order (click the vehicle or press the deploy key) and flattens the ground around it to the height of the cell it stands on. The area is the foundation of the pavement structure (the first buildable type with `ToTile=` its owner may build, 4x4 in the stock rules) with the vehicle's cell at its centre. Every `LevelRate=` game frames (default `30`) one cell moves one height step, through the same height change that craters use, and `LevelAnim=` (default none) plays on that cell. Any new order stops the work. Cells that a crater cannot reshape are left alone, as are water, cliff, beach, ice and tunnel ground. The deploy cursor shows the no-deploy sign when nothing in the area can change.

A job is refused outright, at no cost, when any cell of the area or of the ring around it holds a building (gates, laser fences and Firestorm walls included), a wall, a bridge or a cliff, or when any cell of the area cannot be reshaped. The vehicle may do `LevelCharges=` jobs (default `5`; 0 or less means no limit); a job counts once it changes a cell, and the owner sees the jobs left as pips. After a job, a new one waits `LevelCooldown=` game frames (default `300`). When the last job ends, the vehicle fades out over two seconds and leaves the game with no explosion and no kill or loss recorded. The no-deploy cursor also shows while the cooldown runs, a job is running or no jobs are left.

The keys take effect under the Definitive ruleset only. The Definitive ruleset sets them on the GDI and Nod excavators (`GEXC`, `NEXC`) with `LevelRate=30`, `LevelAnim=DIG`, `LevelCharges=5` and `LevelCooldown=300`. Saves carry the keys and each vehicle's jobs spent, cooldown and fade.
