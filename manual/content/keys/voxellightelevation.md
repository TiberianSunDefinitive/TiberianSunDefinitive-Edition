---
key: VoxelLightElevation
summary: "Vertical voxel lighting angle in degrees."
see_also: ["VoxelLightAzimuth", "VoxelShadowOffset"]
when_omitted:
  kind: value
  value: "45"
---

Set in `[AudioVisual]`. Tilts the directional voxel light upward in degrees using the voxel renderer's truncated pi constant. Non-finite values keep the existing setting. Changes rebuild the directional light table and invalidate both CPU and GPU voxel caches.
