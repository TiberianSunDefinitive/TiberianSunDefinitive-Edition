---
key: AerialRefinery
summary: Marks a refinery structure that accepts aerial harvesters docking overhead.
when_omitted:
  kind: value
  value: "no"
---

When set to `yes` on a BuildingType, units with `AerialHarvester=yes` that list this building in `Dock=` can approach, hover at `DockingAltitude=`, and unload harvested Tiberium here.
