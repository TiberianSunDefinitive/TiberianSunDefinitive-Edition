---
key: DamageSplit
summary: "The number the counted damage of a hit is divided by."
see_also: ["DamageScale"]
when_omitted:
  kind: value
  value: "1"
---

Read as 1 to 1000. The hit deals the damage counted by [`DamageScale=`](/keys/damagescale/) divided by the split, and the remainder is one more point with a chance of remainder in `DamageSplit`.
