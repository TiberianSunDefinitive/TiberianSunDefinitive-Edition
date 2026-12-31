---
title: No upright line wanders over the map in an ion storm
category: fix
release: 26.12.21
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

The light of an ion storm, ground fog and Tiberium haze could jump in brightness along a straight line, which moved over the map with the weather. Like the water since 26.12.20, their noise now has one value at every corner of its grid.
