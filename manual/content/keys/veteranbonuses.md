---
key: VeteranBonuses
summary: This type's own Veteran rank bonus list, in place of its class's.
see_also: ["system:veterancy", "RankBonuses", "InfantryVeteranBonuses"]
when_omitted:
  kind: computed
  note: "The class list of the rules ([General] InfantryVeteranBonuses, VehicleVeteranBonuses, AircraftVeteranBonuses or BuildingVeteranBonuses)."
---

A comma-separated list of ability tokens in an infantry, vehicle, aircraft or building type's section, parsed like [`VeteranAbilities`](/keys/veteranabilities/). While [`RankBonuses=yes`](/keys/rankbonuses/), a type that names this key adds this list, not its class's, to its own [`VeteranAbilities`](/keys/veteranabilities/) at the start of a match. `VeteranBonuses=none` gives the type no Veteran bonuses at all. A type with `Trainable=no` gets no bonuses whatever this key says.

```ini title="YRPARITY.INI"
[HARV]
VeteranBonuses=STRONGER
EliteBonuses=none
```
