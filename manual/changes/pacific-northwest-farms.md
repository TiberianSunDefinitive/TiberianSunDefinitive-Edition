---
title: Add abandoned farms to random maps of the Pacific Northwest
category: feature
release: 26.12.20
targets:
- type: format
  id: theater-control
  effect: changed
- type: system
  id: map-generation
  effect: changed
---

Beside a road of a Pacific Northwest random map there can now lie an abandoned farm: a track with a barn, a silo and a house, and two to six fields of ploughed soil, stubble, cabbages gone wild and given-up ground, some with a flooded cranberry bed, hop poles or an orchard. Ditches, fences with open gates, a tractor and what else was left behind stand round them. Units cross the fields, and structures can be built on them. Maps up to 180 cells have at most one farm, larger ones up to three.

A `[Farms]` section in the theater control file lists the buildings and things, and its `PerMap` sets how many farms there are. A theater without the section, or without the tile sets of the farm, generates the same maps as before.

What grows on a field turns where Tiberium comes near, and follows it during the game.
