---
key: VoxelLightAzimuth
summary: "Horizontal voxel lighting angle in degrees."
see_also: ["VoxelLightElevation", "VoxelShadowOffset"]
when_omitted:
  kind: value
  value: "0"
---

Set in `[AudioVisual]`. Rotates the directional voxel light around the Z axis in degrees. Non-finite values keep the existing setting. Changes invalidate both CPU and GPU voxel caches without altering object coordinates or simulation randomness.
