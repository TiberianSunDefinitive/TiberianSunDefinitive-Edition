---
key: WakeAnim
summary: "Overrides the moving water wake animation for a vehicle type."
see_also: ["WakeAnimRate", "IdleWakeAnim", "HideWakeWhenCloaked", "Wake"]
when_omitted:
  kind: inherited
  note: "Uses [AudioVisual] Wake."
---

Set in a unit type's `ART.INI` image section. Names an existing animation type spawned while a drive-locomotor vehicle moves over non-bridge water. `none` or an unrecognized name falls back to `[AudioVisual] Wake`.
