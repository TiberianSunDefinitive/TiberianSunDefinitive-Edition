---
key: EBoltIterations
summary: "Number of three-line electric bolt passes drawn per shot."
see_also: ["IsElectricBolt", "EBoltColor1", "EBoltColor2", "EBoltColor3"]
when_omitted:
  kind: value
  value: "1"
---

Set in a weapon type's `RULES.INI` section. Clamped to the range `1` to `8`. Each iteration emits three jagged lines colored by `EBoltColor1`, `EBoltColor2`, and `EBoltColor3`.
