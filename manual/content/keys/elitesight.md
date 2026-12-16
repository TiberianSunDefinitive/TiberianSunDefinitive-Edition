---
key: EliteSight
summary: Radius in cells that an elite object of this type reveals around itself.
see_also: [VeteranSight, Sight, "system:map-visibility"]
when_omitted:
  kind: context-dependent
  note: "An elite sees as far as a veteran of the type."
---

A count of cells that takes the place of [`Sight`](/keys/sight/) once the object is an elite. Zero or less is the same as leaving the key out. The height bonus, the `SIGHT` ability and the cap of ten cells apply to it as they do to `Sight`.

An object sees further the next time it reveals terrain, not at the moment it is promoted.
