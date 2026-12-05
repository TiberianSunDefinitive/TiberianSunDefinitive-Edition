---
title: Bridge heads, rocks in water and water painted on cliff, cave and slope pieces reflect and move
category: fix
release: 26.12.3
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view the stone ends of high and train bridges (the abutments under the deck's ends) were missing from the water's reflection, so the bridge's mirror image stopped short of the banks. The water at their foot now reflects, and the abutments and the bridge heads' own part of the deck are mirrored with the rest of the bridge. Rocks painted in the water tiles are now mirrored in the water around them. Water painted on the Water Caves and Water Slopes pieces, inside the raised part of cliff/water, cave and bridge head pieces, and streams or shallows painted on shore pieces with no open water tile beside them now take the water's waves, sheen and reflections; the rock of those pieces is drawn as before. It changes only what is drawn.
