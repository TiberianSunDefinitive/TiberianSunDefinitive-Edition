---
title: Physical projectile and falling-object water splashes
category: feature
release: 26.12.22
targets:
- type: system
  id: rendering
  effect: changed
- type: system
  id: particle-systems
  effect: changed
---

Adds read-only hydrodynamic water cascades, specular light pillars, 2D GPU wake dipoles, and multiphase projectile, debris, sinking-unit, and ice-break water splashes inside the GPU world view study (`[Benchmark] VfxWater=yes`). Presentation-only and deterministic; simulation state, saves, replays, and multiplayer parity are unchanged.
