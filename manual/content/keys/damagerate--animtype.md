---
key: DamageRate
scope: animtype
summary: "Sets periodic animation damage cadence independently of visual Rate."
when_omitted:
  kind: value
  value: "-1"
---

Negative values follow visual `Rate`. Zero disables periodic animation damage. Positive values apply periodic damage every `max(1, 900 / DamageRate)` frames. Restarted on `Next` transitions.
