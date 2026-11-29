---
title: Remove the dark seams and extra glow from veins
category: fix
release: 0.2.38
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view the slow writhe of vein cells no longer moves the pixels
along the cell's diamond edge, which opened dark one-pixel seams between
neighbouring cells. The warm glow added to the darkest vein pixels and the
flare while a unit is hurt on veins are weaker.
