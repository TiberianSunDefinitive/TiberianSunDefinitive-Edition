---
key: EBoltLifetime
summary: "Lifetime of an electric bolt visual in game frames."
see_also: ["IsElectricBolt", "EBoltSegmentCount"]
when_omitted:
  kind: value
  value: "17"
---

Set in a weapon type's `RULES.INI` section. Clamped to the range `0` to `60`. A value of `0` spawns no bolt. The bolt fades linearly to zero intensity across its lifetime.
