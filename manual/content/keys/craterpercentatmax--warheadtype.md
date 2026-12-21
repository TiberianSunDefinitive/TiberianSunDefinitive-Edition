---
key: CraterPercentAtMax
scope: warheadtype
summary: Fraction of CraterChance remaining at the outer edge of CellSpread.
see_also: [CraterChance, CellSpread]
when_omitted:
  kind: value
  value: "1"
---

Accepts a non-negative fraction or percentage. Scales `CraterChance` linearly from full chance at the impact cell to this share at the outer edge of `CellSpread`. Negative or non-finite values fall back to `1`.
