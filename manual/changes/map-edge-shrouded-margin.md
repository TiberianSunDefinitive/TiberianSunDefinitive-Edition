---
title: Map edge is a soft shroud over the map outside the playable area
category: fix
release: 26.12.0
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

The playable area now keeps its full brightness out to its edge on every side. The map outside it is drawn and lies under shroud, which closes over a cell and a half at the sides and over `36` pixels at the top and bottom; the view stops where the shroud is complete. The shroud and its cloud fill the whole view, so a map smaller than the view no longer sits in black bars, and the black band, the sawtooth notches and the black cut along the edge are gone.
