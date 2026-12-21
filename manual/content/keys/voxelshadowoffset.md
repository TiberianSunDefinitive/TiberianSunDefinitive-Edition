---
key: VoxelShadowOffset
summary: "Scale factor controlling voxel shadow projection offset."
see_also: ["VoxelLightAzimuth", "VoxelLightElevation"]
when_omitted:
  kind: value
  value: "6"
---

Set in `[AudioVisual]`. Multiplies the negated horizontal components of the voxel light vector to place projected voxel shadows. Finite values are clamped to `-64` through `64`; `0` removes the horizontal offset. Changes invalidate both CPU and GPU voxel caches.
