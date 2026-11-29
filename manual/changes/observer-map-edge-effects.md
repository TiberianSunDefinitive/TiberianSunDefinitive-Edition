---
title: Observers no longer see lights, glows and spores past the map edge
category: fix
release: 26.11.5
targets:
- type: system
  id: map-visibility
  effect: changed
---

An observer has no shroud, and the checks that keep lights, Tiberium glows,
spores, Firestorm glows and damage effects off cells outside the playable
area were skipped for them, so effects in the margin around the playable area
drew into the black beyond the edge. Those effects now stop at the edge of the
`LocalSize` area for observers as they do for players. Spores rising from
Tiberium on the top rows of the map also drew a green and blue haze into the
black above the edge, for players and observers alike; a spore is now hidden
once it rises past the edge.
