---
key: CrateGoodie
scope: unittype
label: "Vehicle crate pool"
summary: Whether the vehicle type is in the random pool a unit crate draws from.
see_also: ["system:crates"]
when_omitted:
  kind: value
  value: "no"
---

The draw is reached only when [`UnitCrateType`](/keys/unitcratetype/) names nothing and neither free-vehicle rescue applies. It then picks registered UnitTypes at random and keeps the first that carries this flag, is ownable by the collector's house, and — for the [`BaseUnit`](/keys/baseunit/) type — is being drawn in a match with bases enabled.

A house with no such type to draw is paid [money](/systems/crates/#money-and-free-units) instead.
