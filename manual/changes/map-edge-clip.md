---
title: Lights, glows and particles stop at the map edge, and the classic view ends on whole cells
category: fix
release: 26.11.6
targets:
- type: system
  id: map-visibility
  effect: changed
---

Tiberium haze, ground glows, structure and Tiberium lights, muzzle flashes, rain, snow and
spores are now cut off at a straight line half a cell outside the playable area, for players
and observers, in the GPU and classic views. The haze of a field on the top row no longer
spreads into the black above the map. Where the soft map edge is not drawn (classic view
without the shroud overlay), the view can no longer scroll to the ragged half cells at the sides
and the bottom.
