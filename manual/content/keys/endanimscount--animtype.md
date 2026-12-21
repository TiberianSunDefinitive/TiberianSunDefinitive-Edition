---
key: EndAnimsCount
scope: animtype
summary: "Fixed spawn counts for EndAnims entries."
when_omitted:
  kind: value
  value: "none"
---

Takes priority over `EndAnimsMinimum` and `EndAnimsMaximum` when non-empty. Missing entries default to `1`. Negative counts clamp to `0`.
