---
key: ShareTurretData
summary: Borrows the voxel model of another object type's turret instead of loading one of the animation's own.
see_also: ["ShareSource", "ShareBodyData", "ShareBarrelData", "VoxelIndex"]
when_omitted:
  kind: value
  value: "no"
---

The model comes from the object type named by [`ShareSource`](/keys/sharesource/) rather than from a `.VXL` file of the animation's own. This flag claims the source's turret model, which is a separate file from its body and exists only for a type that carries a turret; a vehicle without one hands over nothing and the piece is never drawn.

The three sharing flags are tested in a fixed order and the first one set decides the part: body, then turret, then barrel. A type carrying [`ShareBodyData=yes`](/keys/sharebodydata/) as well takes the body instead.

A later section of the type that writes none of the three flags, or sets one without naming [`ShareSource`](/keys/sharesource/), keeps the borrowed model. One that writes a flag and sets none of them to `yes` ends the borrowing: the type loads a model of its own, and the lender keeps the one it has.
