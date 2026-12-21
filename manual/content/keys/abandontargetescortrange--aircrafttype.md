---
key: AbandonTargetEscortRange
scope: aircrafttype
summary: "Per-type distance in cells at which an area-guard escort abandons its active target."
when_omitted:
  kind: value
  value: "-1"
---

A positive value overrides `[General] AbandonTargetEscortRange`. Values of `0` or less fall back to the global setting.
