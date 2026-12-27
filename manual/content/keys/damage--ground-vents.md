---
key: Damage
scope: ground-vents
label: Gas of a ground vent
summary: The strength a soldier loses in each second of a ground vent's puff.
see_also: [GasVent, Rate, Reach, Floor]
when_omitted:
  kind: value
  value: "0"
  note: The vents are harmless.
---

From `0` to `1000`. Infantry without protection within [`Reach`](/keys/reach/) of a [`GasVent=yes`](/keys/gasvent/) object loses it in each of the four seconds of a puff, until [`Floor`](/keys/floor/) is reached. `0` turns the vents off. [Ground vents](/formats/theater-control/#ground-vents) shows the whole section.
