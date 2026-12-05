---
title: Veins no longer show a cell grid or pop like respawns
category: fix
release: 26.12.0
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

A destroyed veinhole's veins drew each cell a little smaller than its diamond, so a seam opened along every cell border and the dead patch showed as a grid. Each change the veins made also played on its own cell: a new cell grew from half size, a cell that thickened or only took another variant shrank, dimmed and came back, and after a zoom out the ring of cells newly in view grew in as if they had just spawned. Vein cells are no longer scaled: a new cell fades in, any other change cross-fades from the old picture to the new, and a zoom shows the veins as they are. The veins still grow and recede as the original game has them (a living veinhole adds one to five cells every 20 to 30 seconds at random places along its edge; a dead one's patch recedes one to four cells at a time). Up to 2048 fading vein pictures are kept and drawn (512 and 256 before). It applies in the GPU world view.
