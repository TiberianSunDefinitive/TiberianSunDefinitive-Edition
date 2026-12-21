---
key: OpportunityFire
scope: aircrafttype
summary: "Allows human-owned units to scan for nearby targets during Move and Harvest missions without replacing explicit orders."
when_omitted:
  kind: value
  value: "no"
---

When set to `yes`, passive target scans run during `Move` and `Harvest` missions only when the unit has no existing target, `CanPassiveAcquire` is `yes`, and the unit is not part of a suicide team.
