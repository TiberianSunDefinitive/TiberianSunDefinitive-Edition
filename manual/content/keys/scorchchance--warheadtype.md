---
key: ScorchChance
scope: warheadtype
summary: Probability that an explosion spawns a scorch smudge on each affected cell.
see_also: [ScorchPercentAtMax, CraterChance, CellSpread]
when_omitted:
  kind: value
  value: "0"
---

Accepts a fraction or percentage, clamped to `0.0` through `1.0`. When a scorch spawns on a cell, `CraterChance` is skipped for that cell. Applied to every cell within `CellSpread`, or to the impact cell when `CellSpread` is negative. Zero consumes no random numbers.
