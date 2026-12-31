---
key: NumberOfDocks
summary: Sets the number of simultaneous aircraft landing pads on a building.
see_also: [DockingOffset0, DockingOffset1, DockingOffset2, DockingOffset3, "system:aircraft-operations"]
when_omitted:
  kind: value
  value: "1"
---

Read on a `BuildingType` in `rules.ini` and clamped to `1`–`8`. Allows a single helipad or heliport structure to host, spawn, and reload multiple aircraft simultaneously while contributing `NumberOfDocks` slots to the house aircraft build cap. Pair with [`DockingOffset0`](/keys/dockingoffset0/) through [`DockingOffset7`](/keys/dockingoffset7/) to position each pad. Reloaded from the active ruleset on save load.
