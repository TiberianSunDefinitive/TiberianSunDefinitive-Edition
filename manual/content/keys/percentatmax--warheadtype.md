---
key: PercentAtMax
scope: warheadtype
summary: Share of damage retained at the outer edge of CellSpread.
see_also: [CellSpread]
when_omitted:
  kind: value
  value: "1"
---

Accepts a non-negative fraction or percentage. With non-negative `CellSpread`, damage falls linearly from full value at the center to this share at `CellSpread * CELL_LEPTON_W` before armor scaling and minimum/maximum damage clamps. Negative or non-finite values fall back to `1`.
