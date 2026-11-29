---
title: Scale Horde Defence pressure and unit strength by difficulty
category: feature
release: 0.2.15
targets:
- type: key
  id: LivingCapPercent
  effect: added
- type: key
  id: GroupSizePercent
  effect: added
- type: key
  id: GroupSecondsPercent
  effect: added
- type: key
  id: EarlyBands
  effect: added
- type: key
  id: StrengthPercent
  effect: added
- type: key
  id: DamagePercent
  effect: added
---

The Horde difficulty now scales more than the soldier count. Six `[HordeDefence]` keys each take four values, for Easy, Normal, Hard and Brutal: `LivingCapPercent=` scales the soldier and vehicle living caps, `GroupSizePercent=` the group size, `GroupSecondsPercent=` the time between groups, `EarlyBands=` reads the vehicle and air raid tables that many band levels ahead, and `StrengthPercent=` and `DamagePercent=` scale the horde's armor and firepower. The defaults, `100,100,130,180`, `100,100,125,160`, `100,100,85,65`, `0,0,3,7`, `100,100,115,140` and `100,100,110,125`, leave Easy and Normal as before.
