---
key: CliffLeapLevels
scope: unittype
label: Highest cliff a vehicle leaps
see_also: ["CliffLeap"]
when_omitted:
  kind: value
  value: "4"
  note: A leaping vehicle takes cliffs of 2 to 4 height levels.
---

The highest cliff, in height levels, that a vehicle with `CliffLeap=` leaps, read as 2 to 8 (a larger value is taken as 8). A smaller step is a ramp that every vehicle drives anyway. Without `CliffLeap=` the key has no effect.
