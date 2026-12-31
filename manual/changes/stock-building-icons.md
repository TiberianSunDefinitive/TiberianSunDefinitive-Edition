---
title: Repair and power-off signs on buildings keep the stock shapes and timing
category: fix
release: 26.11.24
targets:
- type: system
  id: production
  effect: changed
---

The repair wrench over a building being repaired and the power-off sign over a powered-down building keep the place and the timing they had in the original game. With HD unit indicators on they are drawn as filled shapes with a dark edge, sharp at every zoom: an open-ended wrench that pulses, and a bolt behind a red ring with a bar. With HD unit indicators off they are the original art (WRENCH.SHP and POWEROFF.SHP), with its frames and palette, at the same whole-pixel scale as other stock sprites at the current zoom, point sampled.
