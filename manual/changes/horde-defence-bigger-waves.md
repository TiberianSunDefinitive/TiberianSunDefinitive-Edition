---
title: Bring more Horde Defence soldiers and vehicles each level
category: balance
release: 26.12.1
targets:
- type: key
  id: CountBase
  effect: changed
- type: key
  id: LivingCap
  effect: changed
- type: key
  id: VehicleBase
  effect: changed
- type: key
  id: VehicleLivingCap
  effect: changed
---

Horde Defence levels are larger and grow faster: solo on Normal, level 1 brings 17 soldiers instead of 11, level 10 brings 72 instead of 40 and level 20 brings 152 instead of 76. The defaults are `CountBase=12`, `CountPerLevel=5` and `CountSquarePerMille=100` (were 8, 3 and 20). Vehicles start at 3 a level and add one per band level (`VehicleBase=3`, `VehiclePerLevelPerMille=1000`, were 2 and 600).

More of them are on the map at once: `LivingCap=160`, `LivingCapPerPlayer=60` and `LivingCapMax=400` (were 120, 40 and 240; the highest accepted value is now 512), and `VehicleLivingCap=16`, `VehicleLivingCapPerPlayer=6` and `VehicleLivingCapMax=48` (were 12, 4 and 30).
