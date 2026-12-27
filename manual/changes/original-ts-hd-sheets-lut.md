---
title: Support continuous HD ground sheets in Snow and 3D color-grading LUTs in the original environments
category: feature
release: 26.12.20
targets:
- type: key
  id: HdArtwork
  scope: client-settings
  effect: changed
- type: system
  id: gpu-world-view
  effect: changed
---

While "HD artwork" is on in the Modern HD view, the Snow and Temperate theaters draw their ground from continuous 4x sheets (`ground.hdg`) and laid-over terrain packs (`terrain*.hdp`) with optional per-environment overrides under `HD\Terrain\<EXT>\Env\<env>\` (so Desert, Mutated, Temperate, Tundra, and Taiga each use biome-authentic ground sheets, cliffs, slopes, and shores) and height-preserving stochastic anti-tiling on organic ground roles while preserving Snow's sky-blue shadows, cold gravel water bed, ice reflection mask, and smooth rock and tundra transitions across cells.

The Temperate, Desert, Mutated, Tundra, and Taiga environments also support 16x16x16 3D color-grading tables across dawn, day, dusk, and night, with optional `.cube` overrides in `HD\Terrain\TEM\` and `HD\Terrain\SNO\`. The grading preserves bright Tiberium, emissive lights, and house colors, softens snow and desert highlight clipping, and keeps night terrain elevation readable. The Classic 1999 view (`F11`) and the simulation, saves, and multiplayer checksums are unchanged.
