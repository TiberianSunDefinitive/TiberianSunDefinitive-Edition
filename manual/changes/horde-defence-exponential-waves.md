---
title: Grow Horde Defence waves by a percentage each level
category: balance
release: 26.12.2
targets:
- type: key
  id: CountGrowthPerMille
  effect: added
- type: key
  id: VehicleGrowthPerMille
  effect: added
- type: key
  id: CountBase
  effect: changed
- type: key
  id: LivingCap
  effect: changed
- type: key
  id: VehicleLivingCap
  effect: changed
---

Horde Defence levels now grow by a fixed percentage, as waves do in a tower defence game: each level brings 12% more soldiers than the one before (`CountGrowthPerMille=120`, `CountBase=16`). Solo on Normal, level 1 brings 16 soldiers, level 10 brings 44, level 20 brings 138 and level 30 brings 428; the growth continues every level, up to 1,000,000 a level. Vehicles grow by 10% a level from the first level that has them (`VehicleGrowthPerMille=100`). Setting either key to 0 restores the older formula.

More of the horde can be on the map at once: `LivingCap=200`, `LivingCapPerPlayer=80` and `LivingCapMax=1100` (were 160, 60 and 400; the highest accepted value is now 2048), and `VehicleLivingCap=24`, `VehicleLivingCapPerPlayer=10` and `VehicleLivingCapMax=120` (were 16, 6 and 48; at most 256). Saves made by this version do not load in older ones.
