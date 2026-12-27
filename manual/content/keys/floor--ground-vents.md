---
key: Floor
scope: ground-vents
summary: The percent of its full strength a soldier keeps in a ground vent's gas.
see_also: [GasVent, Damage]
when_omitted:
  kind: value
  value: "30"
---

From `1` to `100`. The gas of a [`GasVent=yes`](/keys/gasvent/) object takes nothing more from a soldier at or below this share, so a vent never kills. At `100` it hurts nobody.
