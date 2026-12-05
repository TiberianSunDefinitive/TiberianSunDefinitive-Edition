---
title: Water waves no longer trace the tile edges at shores and ice
category: fix
release: 26.12.2
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view the lapping foam lines and the calming of the waves near a shore followed a distance kept one value per map cell, so they ran along the tile rows and turned at the tile corners. They now follow that distance bent by slow noise, so they wander like a real waterline. Where water meets land or ice that is no shore piece (every coast of the snow maps), the waves, sheen and foam now fade out before the tile's straight border instead of stopping on it, and the snow maps draw no lapping lines along such edges, because the ice and snow art paints the real edge there. The art's small ripple also moves at the rim of each water tile and in the water of shore pieces, so no still line marks a tile border. It changes only what is drawn.
