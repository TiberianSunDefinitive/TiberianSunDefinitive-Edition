---
key: BarGate
scope: buildingtype
summary: "Keeps a gate drawn upright across all gate animation frames."
when_omitted:
  kind: value
  value: "no"
---

When set to `yes`, `BuildingClass::Draw_It` uses `ZGRAD_90DEG` for every gate frame rather than switching to `ZGRAD_GROUND` past half-open. Frame selection and blocking stay unchanged.
