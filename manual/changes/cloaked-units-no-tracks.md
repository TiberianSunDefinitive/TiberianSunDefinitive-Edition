---
title: Stop cloaked units leaving tracks and size walker prints to the walker
category: fix
release: 0.2.38
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

Cloaking, cloaked and uncloaking vehicles and infantry no longer press tracks or footprints into snow. A walker's footprint now scales with its model, snow prints are darker than the snow instead of lighter, and walkers and infantry leave no footprint on roads.
