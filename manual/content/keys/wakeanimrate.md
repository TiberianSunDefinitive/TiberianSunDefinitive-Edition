---
key: WakeAnimRate
summary: "Frame interval between moving water wake animations for a vehicle type."
see_also: ["WakeAnim", "IdleWakeAnim", "HideWakeWhenCloaked"]
when_omitted:
  kind: value
  value: "10"
---

Set in a unit type's `ART.INI` image section. Positive values spawn a moving wake whenever `Frame % WakeAnimRate == 0`; values of `0` or less fall back to `10`.
