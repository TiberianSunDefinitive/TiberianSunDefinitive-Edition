---
title: Water fades softly into the shore, and ice on the water reads as one sheet
category: fix
release: 26.12.3
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view the water's waves, sheen, foam and reflections on a shore piece stopped on the painted shore line in hard pixel steps. They now fade out over a few pixels across the line, following how much water the art paints around each pixel; the land art itself is not blurred. In the snow theatre, ice floes and ice sheet edges painted on water tiles were drawn as water, with waves and the water's strong reflection, while the ice tiles beside them were not, so the ice under and beside a bridge showed as a patchwork of lighter and darker diamonds. Those painted ice pixels are now treated as ice: no waves, and the same faint, blurred reflection as the ice tiles, which now reaches the edge of every ice tile. It changes only what is drawn.
