---
key: ShakeXlo
summary: "Minimum horizontal pixel offset for presentation-only screen shake on detonation."
see_also: ["ShakeXhi", "ShakeYlo", "ShakeYhi"]
when_omitted:
  kind: value
  value: "0"
---

Set in a warhead section of `RULES.INI`. When any of `ShakeXlo`, `ShakeXhi`, `ShakeYlo` or `ShakeYhi` is non-zero, projectile detonation triggers a presentation-only shake using `NonCriticalRandomNumber` (even off-screen). Reversed bounds are swapped before picking.

Disabled when the screen-shake accessibility option is off or in frame-checksum mode. Damage and synchronized randomness are unaffected.
