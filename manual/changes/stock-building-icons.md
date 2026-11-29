---
title: Draw the stock repair and power-off icons on buildings
category: fix
release: 26.11.24
targets:
- type: system
  id: production
  effect: changed
---

The repair wrench over a building being repaired and the power-off sign over a powered-down building are the original game's art again (WRENCH.SHP and POWEROFF.SHP), in every visual mode, with the original frames, palette, animation timing and position. They are drawn at the same whole-pixel scale as other stock sprites at the current zoom, point sampled. The HD redraw of the power-off sign is removed. The wrench over a vehicle being healed by a captured Tech Mech Bay is unchanged.
