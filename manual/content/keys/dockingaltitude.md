---
key: DockingAltitude
summary: Sets the overhead hover altitude in leptons for aerial harvesters docking at an aerial refinery.
when_omitted:
  kind: value
  value: "0"
---

Read on a BuildingType with `AerialRefinery=yes`. Clamped to non-negative integers; `0` uses the default aerial docking height above the building's ground elevation.
