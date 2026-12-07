---
title: Map edge closes at the playable boundary and follows the shroud border slider
category: fix
release: 26.12.3
targets:
- type: system
  id: gpu-world-view
  effect: changed
- type: key
  id: ShroudBorderWidth
  effect: changed
---

The view no longer runs past the playable area. The shroud is now complete half a cell inside the outermost playable tips, so no ground outside the playable area shows on any side (on Casey Canyon the railway no longer ends in a blunt stub at the right edge), and the view stops there. The shroud closes over the playable area's own border instead, over one cell plus the Options shroud border width at the sides and half as many pixels at the top and bottom: `0` gives one cell, the default `0.5` a cell and a half, `5` six cells. Before, the border width slider did not reach this edge at all. At the top the line stays straight across the view rather than rising per column, set high enough that cliff tops along the upper edge stay in view while the map outside the playable area stays under the shroud.
