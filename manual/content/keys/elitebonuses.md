---
key: EliteBonuses
summary: This type's own Elite rank bonus list, in place of its class's.
see_also: ["system:veterancy", "RankBonuses", "InfantryVeteranBonuses"]
when_omitted:
  kind: computed
  note: "The class list of the rules ([General] InfantryEliteBonuses, VehicleEliteBonuses, AircraftEliteBonuses or BuildingEliteBonuses)."
---

A comma-separated list of ability tokens in an infantry, vehicle, aircraft or building type's section, parsed like [`VeteranAbilities`](/keys/veteranabilities/). While [`RankBonuses=yes`](/keys/rankbonuses/), a type that names this key adds this list, not its class's, to its own [`EliteAbilities`](/keys/eliteabilities/) at the start of a match. `EliteBonuses=none` gives the type no Elite bonuses at all. A type with `Trainable=no` gets no bonuses whatever this key says.

```ini title="YRPARITY.INI"
[HARV]
VeteranBonuses=STRONGER
EliteBonuses=none
```
