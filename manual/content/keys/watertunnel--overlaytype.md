---
key: WaterTunnel
scope: overlaytype
summary: "Marks a `LAND_TUNNEL` cell carrying this overlay as `PASSABLE_WATER`."
when_omitted:
  kind: value
  value: "no"
---

Takes effect only when the cell's land type is `LAND_TUNNEL`. Non-tunnel cells keep their standard overlay passability checks.
