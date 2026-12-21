---
key: ShakeXhi
summary: "Maximum horizontal pixel offset for presentation-only screen shake on detonation."
see_also: ["ShakeXlo", "ShakeYlo", "ShakeYhi"]
when_omitted:
  kind: value
  value: "0"
---

Set in a warhead section of `RULES.INI`. Paired with `ShakeXlo` to bound horizontal pixel shake on projectile detonation using presentation randomness. Reversed bounds are swapped before picking.
