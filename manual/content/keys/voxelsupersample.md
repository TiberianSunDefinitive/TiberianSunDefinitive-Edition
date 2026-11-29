---
key: VoxelSupersample
summary: "Whether voxel vehicles and aircraft are drawn at twice their size and averaged down."
when_omitted:
  kind: value
  value: "yes"
---

Read from `[Video]`, in the GPU world view with the Modern HD look. Each screen pixel takes the mean colour of its 2 by 2 block, which smooths the edges between faces and the shading steps inside the vehicle. The outline, depth and lighting stay those of the normal drawing.
