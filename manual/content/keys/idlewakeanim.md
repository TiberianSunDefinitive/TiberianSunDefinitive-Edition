---
key: IdleWakeAnim
summary: "Attached wake animation shown while a vehicle rests on water."
see_also: ["WakeAnim", "WakeAnimRate", "HideWakeWhenCloaked"]
when_omitted:
  kind: value
  value: "none"
---

Set in a unit type's `ART.INI` image section. Names an existing animation type attached to a stationary, grounded, active vehicle over non-bridge water. Moving, lifting off, entering limbo, leaving water, or deletion removes the attached wake; reloading adopts an already attached matching animation rather than duplicating it.
