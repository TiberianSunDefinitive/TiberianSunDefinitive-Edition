---
key: NoSpawnAlt
scope: aircrafttype
label: Object types
see_also: ["WaterAlt", "Spawns", "Image"]
when_omitted:
  kind: value
  value: "no"
---

Set in a voxel unit's `RULES.INI` section. When enabled and `<GraphicName>WO.VXL`/`.HVA` exist, the unit draws `NoSpawnVoxel` instead of its normal hull whenever it is an active spawner with zero docked aircraft.
