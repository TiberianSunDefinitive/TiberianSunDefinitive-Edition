---
key: ShareBodyData
summary: Borrows the voxel model of another object type's body instead of loading one of the animation's own.
see_also: ["ShareSource", "ShareTurretData", "ShareBarrelData", "VoxelIndex"]
when_omitted:
  kind: value
  value: "no"
---

The model comes from the object type named by [`ShareSource`](/keys/sharesource/) rather than from a `.VXL` file of the animation's own. This flag claims the source's body model — the one the source's own instances are drawn from.

The three sharing flags are tested in a fixed order and the first one set decides the part: body, then turret, then barrel. Setting more than one is therefore not additive, and a type carrying both this flag and [`ShareTurretData=yes`](/keys/shareturretdata/) takes the body.

A later section of the type that writes none of the three flags, or sets one without naming [`ShareSource`](/keys/sharesource/), keeps the borrowed model. One that writes a flag and sets none of them to `yes` ends the borrowing: the type loads a model of its own, and the lender keeps the one it has.
