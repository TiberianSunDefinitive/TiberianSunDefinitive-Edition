---
key: FreeUnitOnCapture
summary: Grants the building's FreeUnit when captured by an enemy house instead of only on construction.
when_omitted:
  kind: value
  value: "no"
---

Read on a BuildingType. When `yes`, the first non-scenario capture spawns the building's `FreeUnit=` for the capturing house, guarded so repeated recaptures do not spawn duplicate free units.
