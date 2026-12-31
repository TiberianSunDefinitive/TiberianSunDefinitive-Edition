---
title: Find room for more on Tokyo and Pacific Northwest maps
category: fix
release: 26.12.21
targets:
- type: system
  id: map-generation
  effect: changed
---

On every random map with a railway its line is now chosen before the towns, tech structures, half plateaus and high bridges, and these keep off it, so that it is seldom given up later. Roads still cross it.

Where a map has no place that suits a thing in every way, a poorer one is taken:

- a road tunnel that saves 6 cells of the way round instead of 15;
- a high bridge that saves 10 cells instead of 24;
- a logged clearing with rocks or a slope at its edge, and after that one 15 cells from a start instead of 18;
- a farm with a short track and a single field, near other houses if need be.

Tokyo maps can now have harbors and walks along their lakes: the generator had not noted where the lakes of these maps are. Towns of the map made before no longer influence the next one.
