---
key: ScorchPercentAtMax
scope: warheadtype
summary: Fraction of ScorchChance remaining at the outer edge of CellSpread.
see_also: [ScorchChance, CellSpread]
when_omitted:
  kind: value
  value: "1"
---

Accepts a non-negative fraction or percentage. Scales `ScorchChance` linearly from full chance at the impact cell to this share at the outer edge of `CellSpread`. Negative or non-finite values fall back to `1`.
