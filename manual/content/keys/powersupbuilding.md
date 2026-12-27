---
key: PowersUpBuilding
summary: The ObjectType ID of the structure this type plugs into as an upgrade.
see_also: ["system:power"]
when_omitted:
  kind: value
  value: none
---

A type that names a host is placed onto an existing structure instead of onto the ground. The placement is accepted when the target cell holds a structure of the named type, matched without regard to letter case, owned by the same house and with a free [upgrade slot](/keys/upgrades/). The plug is then absorbed: its own object is deleted and the host records it in that slot. A host that is full, of the wrong type, or owned by someone else refuses the placement.

Once absorbed, the plug's [`Power=`](/keys/power/#scope-buildingtype) is added to the host's contribution before the host's health scales it, so a turbine on a half-destroyed plant delivers half of its own rating too.

:::note[The plug's Image ID names the animation in its slot]
The slot a plug fills runs the animation named after the plug's own Image ID, whatever the host's `PowerUp<n>Anim=` says. [How the upgrade slots are filled](/systems/building-animations/#how-the-upgrade-slots-are-filled) covers it.
:::
