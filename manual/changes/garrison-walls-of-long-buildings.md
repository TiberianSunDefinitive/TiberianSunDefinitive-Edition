---
title: Post the soldiers of a held building that is not square along its own walls
category: fix
release: 26.12.20
targets:
- type: system
  id: capture
  effect: changed
---

Soldiers inside a building with `CanBeOccupied=yes` whose `Foundation` is not square, such as `4x2` or `2x4`, now stand, fire and pile up their sandbags along its two front walls. The lengths of the two walls were swapped, so the sandbags lay across the building and shots came from beside it. Every building of this kind in the shipped rules has walls measured from its picture and is unchanged.
