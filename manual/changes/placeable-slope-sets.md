---
title: Add sand and grass slope sets for map makers
category: feature
release: 26.12.2
targets:
- type: format
  id: scenario-terrain
  effect: changed
---

Two new tile sets in the temperate theatre hold every stock slope with sand ("Sand Slopes", tile set 88, tiles 1066 to 1085) or grass ("Green Slopes", tile set 89, tiles 1086 to 1105) laid on it: tile N of a set is ramp type N. A map maker places one where that slope lies. The slope keeps its shape and height; it takes the land type and radar colour of its ground, and the flags of the stock ramp set. Sand and grass beside it count it as their own ground, so no clear edge is left between them. A placed slope wins over the ground the picture lays on stock slopes.

The game makes the tiles itself from the stock slopes and the plain sand and grass tiles, declared in `LATGEN.INI` (`Slopes=yes`), and writes them with their `[TileSetNNNN]` sections for the FinalSun map editor into `Cache\LatGen\editor\TEMPERAT`. Stock maps and saves are unchanged. Every machine in a match needs the same `LATGEN.INI`; it is part of the data the lobby compares.
