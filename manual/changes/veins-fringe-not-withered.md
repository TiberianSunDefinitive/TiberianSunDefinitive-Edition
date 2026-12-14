---
title: Vein fringe at the map's edge keeps the living vein colour
category: fix
release: 26.12.13
targets:
- type: system
  id: veins
  effect: changed
---

In the GPU world view, a vein field that grew to the edge of the playable map drew a row of dark brown triangles along that edge. The thin vein cells the field lays just outside the edge belong to no veinhole in the simulation, and since 26.12.12 such cells were drawn fully withered. A vein cell now belongs to the patch of a neighbouring cell when it has none of its own, so the edge row draws and moves with the living field. A vein cell with no owned neighbour still withers, and the whole patch of a destroyed veinhole still withers as before. Drawing only; the simulation is unchanged.
