---
key: EBoltSegmentCount
summary: "Number of segments along each electric bolt polyline."
see_also: ["IsElectricBolt", "EBoltIterations", "EBoltDeviation"]
when_omitted:
  kind: value
  value: "8"
---

Set in a weapon type's `RULES.INI` section. Clamped to the range `1` to `64`. Higher values yield finer jagged subdivision between the pinned firing and target endpoints.
