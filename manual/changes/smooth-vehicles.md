---
title: Smooth vehicles in the GPU world view
category: feature
release: 0.2.21
targets:
- type: key
  id: VoxelSupersample
  effect: added
---

With the GPU world view on and the Modern HD look, voxel vehicles and aircraft are also drawn at twice their size and each screen pixel takes the mean colour of its 2 x 2 block, so edges between faces, panel lines and shading steps inside the vehicle are smoothed. The outline, depth and lighting stay those of the normal drawing. `[Video] VoxelSupersample=` (default `yes`), also the row "Smooth vehicles" on the Video options page, turns it off. The Classic look and the classic view ignore it.
