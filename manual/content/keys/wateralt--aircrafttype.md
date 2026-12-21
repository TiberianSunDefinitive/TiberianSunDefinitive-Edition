---
key: WaterAlt
scope: aircrafttype
label: Object types
see_also: ["Voxel", "Image"]
when_omitted:
  kind: value
  value: "yes for APC, no otherwise"
---

Set in an object type's `RULES.INI` section. When enabled and `<GraphicName>W.VXL`/`.HVA` exist, the unit draws `WaterVoxel` instead of its normal hull while over `LAND_WATER`, off bridges, and below one cell level (`LEVEL_LEPTON_H`). Turret (`AuxVoxel`) and barrel (`AuxVoxel2`) models remain separate so turreted types can carry both a turret and a water alternate. Body, turret, barrel, and water parts load independently so a missing optional part leaves a valid body intact.
