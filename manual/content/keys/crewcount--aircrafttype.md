---
key: CrewCount
scope: aircrafttype
summary: "Maximum number of crew survivors spawned when a crewed object is destroyed."
when_omitted:
  kind: value
  value: "1"
---

Clamped to `[0, 32]`. Used by `TechnoClass::How_Many_Survivors` and `UnitClass::Take_Damage`. Building survivor counts remain cost-based.
