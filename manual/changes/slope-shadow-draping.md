---
title: Cast shadows drape cleanly across terrain slopes
category: fix
release: 26.12.20
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

Ground shadows cast by 3D vehicles, walkers, infantry and buildings now drape per pixel onto the terrain depth surface across uphill and downhill ramps, ramp transitions and soft terrain slopes instead of clipping under the ground. Foreground cliffs, structures, walls, units and elevated bridge decks keep their normal occlusion, and vertical draw shifts from movement interpolation and soft terrain carry matching depth-key compensation. Only rendering changes; simulation state and sync are unchanged.
