---
key: AllowBuilding
summary: Controls whether structures may be placed on tiles in this tile set.
see_also: [AllowBurrowing, AllowTiberium]
when_omitted:
  kind: value
  value: "yes"
---

Read per `[TileSetNNNN]` section in a theater control file. When set to `no`, base construction is blocked on tiles belonging to that set while keeping the ground passable for units, allowing urban roads, sidewalks, plazas, and crosswalks to remain open while reserving base placement for parks and clear ground.
