---
key: ShakeYlo
summary: "Minimum vertical pixel offset for presentation-only screen shake on detonation."
see_also: ["ShakeYhi", "ShakeXlo", "ShakeXhi"]
when_omitted:
  kind: value
  value: "0"
---

Set in a warhead section of `RULES.INI`. Paired with `ShakeYhi` to bound vertical pixel shake on projectile detonation using presentation randomness. Reversed bounds are swapped before picking.
