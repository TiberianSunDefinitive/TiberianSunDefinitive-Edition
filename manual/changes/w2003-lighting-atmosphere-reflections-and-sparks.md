---
title: Classic cell LightSourceClass lighting, atmospheric/cloud restoration, softer wave reflections, and pinpoint sparks
category: fix
release: 26.12.9
targets:
  - type: system
    id: gpu-world-view
    effect: changed
---

Refines GPU world illumination, atmospheric shading, water reflections, and combat spark scale (`light.cpp`, `gputerrain.cpp`, `cell.cpp`, `tactical.cpp`, `atmosphere.h`, `ion.cpp`, `gputerrain.h`, `fs_waterfx.sc`, `combatfx.cpp`, `shaderfx.cpp`, `shaderfx.h`, `sprite_replace.h`):

- **GPU-driven classic `LightSourceClass` cell lighting**: adds `LightSourceClass::IsGpu3DLight` and `Has_Cell_Base_Lights()` so only visible `GALITE` and `GATECH` structures emit GPU 3D panel/dome lights, restoring classic per-cell tinted lighting for `INGALITE`, `REDLAMP`–`PURPLAMP`, and scenario/map light sources.
- **Atmospheric particles and cloud shadows**: raises `CLUSTER_AMBIENT_SHARE` (`0.15 -> 0.65`) for fuller atmospheric particle presence and restores richer fair-weather (`0.11 -> 0.18`) and overcast (`0.22 -> 0.29`) cloud shadow contrast.
- **Softer wave-conforming water reflections and deck occlusion**: reduces open-water `REFLECT_WATER` (`0.55 -> 0.36`), modulates mirror intensity by local wave slope, tints and compresses bright highlights against the water below, and occludes upright vehicles/sprites standing on elevated bridge decks from reflecting onto water beneath the deck soffit.
- **Minimal pinpoint projectile and damage sparks**: halves impact spark tier counts (`SPARKS_PER_TIER`), shortens spark streaks (`1.4..3.6/5.0 px`) and half-widths (`0.35 px`), reduces flash/damage emitter spark alpha and frequency, and removes the secondary `GPU_CFX_GLOW` halo from `Spark_Particle`.
