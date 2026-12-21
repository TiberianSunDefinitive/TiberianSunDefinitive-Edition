---
key: SpreadMax
scope: tiberium
summary: "Maximum number of cells processed per Tiberium spread pass."
when_omitted:
  kind: value
  value: "25"
---

Caps the spread pass count independently of `GrowthMax`. Non-positive values fall back to `25`; values above `10000` clamp to `10000`. Pass caps below `5` also lower the minimum floor to match.
