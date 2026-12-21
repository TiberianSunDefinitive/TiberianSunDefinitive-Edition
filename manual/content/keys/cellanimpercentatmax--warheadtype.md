---
key: CellAnimPercentAtMax
scope: warheadtype
summary: Fraction of CellAnimChance remaining at the outer edge of CellSpread.
see_also: [CellAnimChance, CellAnim, CellSpread]
when_omitted:
  kind: value
  value: "1"
---

Accepts a non-negative fraction or percentage. Scales `CellAnimChance` linearly from full chance at the impact cell down to this share at the outer edge of `CellSpread`. Negative or non-finite values fall back to `1`.
