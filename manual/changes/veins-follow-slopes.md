---
title: Veins follow slopes without breaks
category: fix
release: 26.12.13
targets:
- type: system
  id: veins
  effect: changed
---

In the GPU world view, a vein field that grew over the sloped rows between terraces broke into loose strands along every row. A straight slope carried the thin stock slope pieces, and the other slopes drew a flat piece at their lower level that left the raised half bare. Veins on a slope now draw the full vein piece laid onto the slope, so the mesh runs from the lower terrace up to the higher one. Flat vein fields look as before. Drawing only; the simulation is unchanged.
