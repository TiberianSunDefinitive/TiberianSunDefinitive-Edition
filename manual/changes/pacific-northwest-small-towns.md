---
title: Add small towns to random maps of the Pacific Northwest
category: feature
release: 26.12.20
targets:
- type: format
  id: theater-control
  effect: changed
- type: system
  id: map-generation
  effect: changed
- type: key
  id: Foundation
  scope: buildingtype
  effect: changed
---

The first settlement of a Pacific Northwest random map, and about one in three of the others, is now a small town: a paved main street with side streets, and houses, shops, a motel, a filling station, a fire hall, a chapel and a water tank with their fronts to them. Canneries, boathouses and a lighthouse stand by the water, sawmills in the woods, ranger stations beside the roads and fire lookouts over the cliffs. A `[Town]` section in the theater control file lists the buildings; a theater without one generates the same maps as before.

`Foundation` accepts `2x4`, the footprint of a motel whose front looks to the lower right or the upper left of the screen.
