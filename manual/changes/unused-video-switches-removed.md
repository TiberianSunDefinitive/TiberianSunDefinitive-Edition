---
title: Three Video options removed
category: fix
release: 26.12.20
targets:
- type: key
  id: BlendGround
  effect: removed
- type: key
  id: VoxelSupersample
  effect: removed
- type: key
  id: WaterDepth
  effect: removed
---

The rows "Blend ground tiles", "Smooth vehicles" and "Water depth" are gone from the Video options page. Ground blending is always on; the other two changed nothing. Old `[Video]` `BlendGround`, `VoxelSupersample` and `WaterDepth` entries in `SUN.INI` are ignored and are no longer written.
