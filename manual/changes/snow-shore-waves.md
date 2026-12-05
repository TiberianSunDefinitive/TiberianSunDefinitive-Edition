---
title: Snow map shores have waves and foam along the painted bank
category: fix
release: 26.12.3
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view the water painted inside the snow maps' shore pieces stayed flat: no waves, sheen, reflections or foam, so the river banks looked dead next to the open water, most of all in a lightning flash. That water now takes the same layers as the water tiles beside it, and the lapping foam follows the bank as the art paints it, not the square tile borders. The snow and rock of those pieces look as before. Ice sheets still take no waves or foam. It changes only what is drawn.
