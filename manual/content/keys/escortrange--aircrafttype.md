---
key: EscortRange
scope: aircrafttype
summary: "Per-type distance in cells before an idle area-guard escort returns to its guarded unit."
when_omitted:
  kind: value
  value: "-1"
---

A positive value overrides `[General] EscortRange`. Values of `0` or less fall back to `[General] EscortRange` and then to the stock follow distance.
