---
key: VehicleGrowthPerMille
scope: horde-defence
label: "Horde vehicle growth"
when_omitted:
  kind: value
  value: "100"
---

Read from `[HordeDefence]`, held between 0 and 1000. From the first level that brings horde vehicles, each level brings VehicleGrowthPerMille thousandths more than the one before: round(D x [`VehicleBase`](/keys/vehiclebase/) x (1 + VehicleGrowthPerMille / 1000)^S x (1 + `VehiclePlayerScalePercent`% x (P - 1))), with S the levels past that first level. With 100 (+10% a level) solo Normal over 100 levels brings 3 vehicles at level 25 and 5 at level 30. With 0 the count grows by `VehiclePerLevelPerMille` thousandths of a vehicle per band level instead.
