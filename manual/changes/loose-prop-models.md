---
title: Draw crates, barrels and pipes of the maps from 3D models
category: feature
release: 26.12.21
targets:
- type: key
  id: Vehicle3D
  scope: client-settings
  effect: changed
---

The crates, barrels, pipe bundles and planks that lie about on maps (`CRAT01` to `PALET04`) are drawn from a model when `HD\Vehicles\` holds one of that name, such as `DRUM01.TSM`, and `DRUM01_W.TSM` in winter. Without a model they keep their pictures.
