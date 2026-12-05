---
key: CliffLeapDamage
scope: unittype
label: Strength lost landing a cliff leap
see_also: ["CliffLeap", "CliffLeapLevels"]
when_omitted:
  kind: value
  value: "2"
  note: A leaping vehicle loses 2 percent of its full strength each time it lands a leap.
---

The percent of its full strength, 0 to 100, that a vehicle with `CliffLeap=` loses when it lands a leap under the Definitive rules. It loses at least 1 point and never its last one, so a landing never destroys it. `CliffLeapDamage=0` makes landings free. The short hop to a free cell beside a taken landing costs nothing.
