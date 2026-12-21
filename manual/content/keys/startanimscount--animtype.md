---
key: StartAnimsCount
scope: animtype
summary: "Fixed spawn counts for StartAnims entries."
when_omitted:
  kind: value
  value: "none"
---

Takes priority over `StartAnimsMinimum` and `StartAnimsMaximum` when non-empty. Missing entries default to `1`. Negative counts clamp to `0`.
