---
key: DockingOffset0
summary: Lepton offset from the building center for aircraft docking pad slot 0.
see_also: [NumberOfDocks, "system:aircraft-operations"]
when_omitted:
  kind: value
  value: "0,0"
---

Read on a `BuildingType` in `rules.ini` as a 2D `(x,y)` lepton offset from `Center_Coord()` for landing pad slot `0` when `NumberOfDocks` enables multi-pad docking. Reloaded from the active ruleset on save load.
