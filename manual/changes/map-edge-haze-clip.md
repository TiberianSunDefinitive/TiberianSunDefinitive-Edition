---
title: Tiberium haze and glows are cut at the map edge, and the edge state is logged
category: fix
release: 26.11.11
targets:
- type: system
  id: map-visibility
  effect: changed
---

The Tiberium haze and glow pass is now cut at the edge of the playable area
where it is drawn, as the lights and weather particles already were, so a field
on the top rows cannot leave a soft green or blue cloud in the black above the
map. The soft edge's border box is also recomputed every frame instead of only
when the shroud is rebuilt. The debug log gains an `[EDGE_STATE]` line at the
start of each session, and the `[SHROUD_EDGE]` line now appears in every session
rather than only in the first one of a run.
