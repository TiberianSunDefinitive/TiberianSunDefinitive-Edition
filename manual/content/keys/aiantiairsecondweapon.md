---
key: AIAntiAirSecondWeapon
summary: Lets the computer rate an object as anti-aircraft by its second weapon when its first weapon cannot hit aircraft.
see_also: ["system:ai-base-building", AA]
when_omitted:
  kind: value
  value: "yes"
---

Under the Definitive rules, the computer rates an object as an anti-aircraft threat from its first weapon, or from its second weapon when the first weapon's projectile is not [`AA=yes`](/keys/aa/) and the object has a second weapon. An object whose only aircraft-capable weapon is the second one therefore counts as air defence when the computer stations new units and scores its base defence zones. `no` rates by the first weapon only, as the original game does.

The original rules always rate by the first weapon and ignore this key. Every machine in a network game reads the value from the same rules.
