---
key: RepairBay
summary: The BuildingType a vehicle or aircraft heads for when it is ordered to be repaired.
see_also: ["system:repair"]
when_omitted:
  kind: value
  value: "none"
---

The match is on the exact type: a repair order looks for the nearest building of this type belonging to the ordering house or an ally, reachable in the same movement zone for a ground unit, and willing to take the object in. A computer house's damaged aircraft use the same search. No repair order names any other destination, so the player reaches a second depot type only by driving a vehicle onto it — though a computer vehicle's automatic search covers every [`UnitRepair=yes`](/keys/unitrepair/) building regardless of this setting.

Whether the building can actually repair anything is [`UnitRepair`](/keys/unitrepair/)'s business. A type named here without that flag turns every arrival away. A unit ordered to repair keeps searching for as long as its house or an ally owns a working `UnitRepair=yes` building, and gives the order up when there is none.

This setting does not decide whether a selected player-controlled aircraft can enter a clicked building. That direct action accepts any idle, empty `UnitRepair=yes` building or helipad.

With no type named here, a repair order finds nowhere to go, and a harvester that has run out of Tiberium is not sent to the pad to be sold.
