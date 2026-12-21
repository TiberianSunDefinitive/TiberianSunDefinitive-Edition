---
key: AllowVeins
scope: tile-controls
summary: "Controls whether veinhole veins may spread onto cells using this tile set."
when_omitted:
  kind: value
  value: "yes"
---

When set to `no`, `CellClass::Can_Place_Veins` refuses new veins on cells belonging to this tile set while preserving existing land, slope, overlay, and neighbor checks. Invalid tile indices fall back to `ISOTILE_FIRST`.
