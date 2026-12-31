---
title: Draw whole Tiberium fields as 3D models at every zoom
category: feature
release: 26.12.21
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

With the HD artwork, every Tiberium cell in view is now a 3D model, from the widest view to the closest, and from the first stage of growth. New crystals rise out of the ground as a cell grows and sink back when it is harvested. Fields follow every slope and throw a small shadow by day. Their green and blue are those of 26.12.16 again: emerald and deep blue by day, and a shine of mint and ice blue at night. There is no longer a limit on how many cells are drawn this way.

This needs the Tiberium model files with growth stages. With older files, or on graphics cards without instancing, the fields look as they did before.
