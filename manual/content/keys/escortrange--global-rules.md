---
key: EscortRange
scope: global-rules
summary: "Global default distance in cells before an idle area-guard escort returns to its guarded unit."
when_omitted:
  kind: value
  value: "-1"
---

Applies when the unit type does not specify a positive `EscortRange`. Stored in leptons; values of `0` or less keep the stock follow distance.
