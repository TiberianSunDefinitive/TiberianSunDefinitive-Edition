---
key: MiddleAnimsCount
scope: animtype
summary: "Fixed spawn counts for MiddleAnims entries."
when_omitted:
  kind: value
  value: "none"
---

Takes priority over `MiddleAnimsMinimum` and `MiddleAnimsMaximum` when non-empty. Missing entries default to `1`. Negative counts clamp to `0`.
