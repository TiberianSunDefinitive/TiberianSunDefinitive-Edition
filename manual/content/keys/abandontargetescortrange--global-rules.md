---
key: AbandonTargetEscortRange
scope: global-rules
summary: "Global default distance in cells at which an area-guard escort abandons its active target."
when_omitted:
  kind: value
  value: "-1"
---

Applies when the unit type does not specify a positive `AbandonTargetEscortRange`. When `EscortRange` is set and this key is unset, the unit keeps pursuing its target.
