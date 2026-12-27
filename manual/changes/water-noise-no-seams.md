---
title: Mist and water no longer show a straight seam
category: fix
release: 26.12.20
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

The mist over water, the waves and the wet ground in the GPU world view are drawn from noise worked out at the
corners of a grid. The graphics driver could work out one corner in two ways that differ in the last digit, and the
noise then jumped along a straight line one grid square long. It was rare near the map's upper left corner and more
common far from it, so mostly large maps showed it. Every corner now has one value.
