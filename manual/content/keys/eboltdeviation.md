---
key: EBoltDeviation
summary: "Scale factor controlling lateral jaggedness of electric bolt lines."
see_also: ["IsElectricBolt", "EBoltSegmentCount"]
when_omitted:
  kind: value
  value: "1.0"
---

Set in a weapon type's `RULES.INI` section. Clamped to the range `0.0` to `10.0`; non-finite values (`NaN`, infinity) clamp to `0.0`. A value of `0.0` draws straight lines between the firing point and target.
