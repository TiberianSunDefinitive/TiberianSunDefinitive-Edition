---
key: DamageScale
summary: "How many times a hit's damage is counted through armor, distance and the minimum damage."
see_also: ["DamageSplit"]
when_omitted:
  kind: value
  value: "1"
---

Read as 1 to 1000. With [`DamageSplit=`](/keys/damagesplit/) the hit then deals the counted damage divided by the split, so a gun that fires N times as often can keep the damage of a slower gun's shot.
