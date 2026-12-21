---
key: CellAnimChance
scope: warheadtype
summary: Probability that an explosion spawns a cell animation on each affected cell.
see_also: [CellAnim, CellAnimPercentAtMax, CellSpread]
when_omitted:
  kind: value
  value: "0"
---

Accepts a fraction or percentage, clamped to `0.0` through `1.0`. Rolled independently of scorch and crater chances on each cell within `CellSpread`, or on the impact cell when `CellSpread` is omitted or negative. Zero consumes no random numbers.
