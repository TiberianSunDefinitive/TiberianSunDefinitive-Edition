---
title: Water depth along shores and vehicles sitting in the water
category: feature
release: 26.12.13
targets:
- type: key
  id: WaterDepth
  effect: added
---

In the GPU world view (true colour) shallow water now shows the ground under it. Next to a beach the bed shows through and fades out about a cell and a quarter from the bank; beside cliffs, rocks, waterfalls, ice, bridge heads and the map's edge the water is deep at once, so no bed shows there (where a beach runs right up to a cliff, as on some snow shores, the bed can still reach the cliff's foot). The bed is wet sand on temperate maps, paler sand in the desert and dark gravel on snow maps; it takes the scene's light, so at night it reads brown. It lies under the waves, caustics, foam and reflections, follows the day and night light, and rough water and rain hide most of it.

A vehicle that can go into water and stands in it (the amphibious APC's raft, a mod's ship) takes the water's colour below a waterline, with a thin foam line where it meets the surface. Land vehicles at the water's edge, units on bridges, aircraft, hover craft and sinking wrecks are left as they were. Vehicles drawn on the CPU path (near lights at night when unit light shadows are on) show no waterline.

The Water depth row on the video options page, kept in `[Video] WaterDepth=`, turns both on. It is off by default for now: its cost at 3840x2160 could not yet be shown to stay within 2 percent of the frame. It changes only what is drawn.
