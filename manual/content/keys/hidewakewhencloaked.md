---
key: HideWakeWhenCloaked
summary: "Suppresses moving and idle water wakes while a vehicle is cloaking or cloaked."
see_also: ["WakeAnim", "WakeAnimRate", "IdleWakeAnim"]
when_omitted:
  kind: value
  value: "no"
---

Set in a unit type's `ART.INI` image section. When set to `yes`, a unit in `CLOAKING` or `CLOAKED` state spawns no moving wake and removes its attached idle wake until it uncloaks.
