---
title: No more roads between cut-off houses on random maps
category: fix
release: 26.12.21
targets:
- type: system
  id: map-generation
  effect: changed
---

The road network of a random map is now joined up from the towns, bridges, shore ways and map edges outwards. A road between two lone houses is laid only when one of the two already has a road to the rest of the network, so short pieces of road that begin and end in open country no longer appear. The same seed and settings give a different map than before where such pieces were laid.
