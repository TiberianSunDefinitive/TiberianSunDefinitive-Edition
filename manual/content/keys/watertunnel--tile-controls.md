---
key: WaterTunnel
scope: tile-controls
summary: "Marks a `LAND_TUNNEL` cell using this tile set as `PASSABLE_WATER`."
when_omitted:
  kind: value
  value: "no"
---

Takes effect only when the cell's land type is `LAND_TUNNEL` and no blocking overlay overrides passability.
