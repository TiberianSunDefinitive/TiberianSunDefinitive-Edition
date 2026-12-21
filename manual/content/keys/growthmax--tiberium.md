---
key: GrowthMax
scope: tiberium
summary: "Maximum number of cells processed per Tiberium growth pass."
when_omitted:
  kind: value
  value: "50"
---

Caps the growth pass count independently of `SpreadMax`. Non-positive values fall back to `50`; values above `10000` clamp to `10000`. Pass caps below `5` also lower the minimum floor to match.
