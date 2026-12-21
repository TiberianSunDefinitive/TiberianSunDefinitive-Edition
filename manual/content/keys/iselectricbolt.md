---
key: IsElectricBolt
summary: "Draws a jagged three-line electric bolt visual instead of a straight weapon laser."
see_also: ["EBoltSegmentCount", "EBoltLifetime", "EBoltIterations", "EBoltDeviation", "EBoltColor1", "EBoltColor2", "EBoltColor3"]
when_omitted:
  kind: value
  value: "no"
---

Set in a weapon type's `RULES.INI` section. When set to `yes` and `EBoltLifetime` is greater than `0`, firing spawns a drawing-only `EBoltDrawClass` using presentation randomness rather than simulation random numbers. Projectile launch, ammunition, damage, and weapon timing stay unchanged.
