---
key: HealAmount
scope: tiberium
summary: "Strength points restored per heal tick on this Tiberium type."
when_omitted:
  kind: value
  value: "-1"
---

A value of `-1` (or any negative number) uses the unit type's `Repair_Step()` with a minimum of `1`. `0` disables healing on this Tiberium type.
