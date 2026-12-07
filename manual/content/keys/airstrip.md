---
key: Airstrip
summary: Marks a BuildingType as a fixed-wing airstrip whose dock slot pool is separate from helipads.
see_also: ["system:aircraft-operations"]
when_omitted:
  kind: value
  value: "no"
---

When enabled, the building serves [`HTOL=yes`](/keys/htol/) aircraft rather than rotorcraft. Construction slot limits (`Is_Pad_Aircraft_Full`) track airstrip buildings and HTOL aircraft in a dedicated pool separate from [`Helipad=yes`](/keys/helipad/) buildings, so owning an airstrip neither grants nor consumes helipad slots. On dock approach the aircraft flies a downwind-to-base-to-final glide pattern aligned to [`RunwayFacing`](/keys/runwayfacing/) and touches down at [`RunwayThresholdOffset`](/keys/runwaythresholdoffset/) before rolling out into its parking spot.
