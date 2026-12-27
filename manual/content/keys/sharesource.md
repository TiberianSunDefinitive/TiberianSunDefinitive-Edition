---
key: ShareSource
summary: The object type a voxel animation borrows its voxel model from.
see_also: ["ShareBodyData", "ShareTurretData", "ShareBarrelData", "VoxelIndex"]
when_omitted:
  kind: value
  value: none
---

Consulted only where one of [`ShareBodyData`](/keys/sharebodydata/), [`ShareTurretData`](/keys/shareturretdata/) or [`ShareBarrelData`](/keys/sharebarreldata/) is set. With none of them set the type loads a `.VXL` of its own, named after its [`Image`](/keys/image/#scope-aircrafttype), and this setting is not read at all.

The value is an ObjectType ID, matched against the InfantryType, VehicleType, AircraftType and BuildingType lists in that order. The model is taken by reference rather than copied: the animation points at the very data the named type draws from, so the two always show the same artwork and the borrowing costs no memory of its own.

```ini title="rules.ini"
[VoxelAnims]
20=MYTURRETDEBRIS ; a VoxelAnimType, registered here so the rules create it

[MYTURRETDEBRIS]
ShareTurretData=yes
ShareSource=MYTANK ; a VehicleType registered in [VehicleTypes]
VoxelIndex=0
MinAngularVelocity=10.0
MaxAngularVelocity=14.0
```

A name matching nothing in those four lists leaves the animation holding no model, and so does a named type that has no model for the part asked for — a type drawn from shapes rather than voxels, or a vehicle without a turret, which has neither turret nor barrel model. Such a piece is still created, still bounces, still damages what it lands on and still expires; it is simply never drawn.

A later section of the type that writes none of the sharing flags, or sets one without naming a source, keeps the borrowed model. One that writes a flag and sets none of them to `yes` ends the borrowing: the type loads a model of its own, and the lender keeps the one it has.
