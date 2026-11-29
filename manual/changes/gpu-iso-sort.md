---
title: Draw ground objects in screen-depth order in the GPU world view
category: feature
release: 0.2.0
targets:
- type: key
  id: IsoSort
  effect: added
---

With the GPU world view on, units, infantry, buildings and other ground-layer objects are drawn in screen-depth order (lepton X + Y), so a vehicle lower and to the right of another is drawn in front of it. When a click lands almost equally close to two units, it picks the one drawn on top. The game's own object order is unchanged. `[Video] IsoSort=` (default `yes`) turns the sort off to restore the original draw order; the classic view ignores it.
