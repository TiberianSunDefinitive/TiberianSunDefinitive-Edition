---
title: Configure voxel lighting direction and shadow offset
category: feature
release: 26.12.18
targets:
- type: key
  id: VoxelLightAzimuth
  effect: added
- type: key
  id: VoxelLightElevation
  effect: added
- type: key
  id: VoxelShadowOffset
  effect: added
---

`[AudioVisual]` accepts optional `VoxelLightAzimuth=` (default `0`), `VoxelLightElevation=` (default `45`) and `VoxelShadowOffset=` (default `6`). Changing an effective value updates the directional voxel light and invalidates CPU and GPU voxel caches without altering simulation state.
