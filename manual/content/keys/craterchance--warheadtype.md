---
key: CraterChance
scope: warheadtype
summary: Probability that an explosion spawns a crater smudge on an affected cell when scorch does not trigger.
see_also: [CraterPercentAtMax, ScorchChance, CellSpread]
when_omitted:
  kind: value
  value: "0"
---

Accepts a fraction or percentage, clamped to `0.0` through `1.0`. Tried only when `ScorchChance` does not spawn a scorch on the cell. Applied to every cell within `CellSpread`, or to the impact cell when `CellSpread` is negative. Zero consumes no random numbers.
