---
key: Rate
scope: ground-vents
label: Pace of a ground vent
summary: The seconds from one puff of a ground vent to its next, on average.
see_also: [GasVent, Damage]
when_omitted:
  kind: value
  value: "45"
---

From `10` to `3600`. The gap between two puffs of one [`GasVent=yes`](/keys/gasvent/) object varies from half to one and a half times this figure. Each vent follows its own order, which depends on its cell and the game frame alone.
