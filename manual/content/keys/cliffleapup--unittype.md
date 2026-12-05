---
key: CliffLeapUp
scope: unittype
label: Vehicle leaps up cliffs
see_also: ["CliffLeap"]
when_omitted:
  kind: value
  value: "yes"
  note: "`CliffLeap=yes` leaps both up and down."
---

Only read with `CliffLeap=yes`. `CliffLeapUp=no` turns it into a drop-only leaper, the same as `CliffLeap=down`. `CliffLeap=down` and `CliffLeap=both` ignore this key.
