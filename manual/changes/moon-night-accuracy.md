---
title: Let the moon change how well units aim at night
category: balance
release: 26.12.2
targets:
- type: system
  id: ion-storms
  effect: changed
---

Under the Definitive rules the night accuracy penalty now follows tonight's moon. Under a first or last quarter moon it is exactly what it was before. Under a full moon it is a quarter smaller: at full night an instant-hit weapon misses 15 shots in 100 instead of 20, and shells and other arcing shots land up to three quarters of a cell off instead of a whole cell. Under a new moon it is a quarter larger: 25 misses in 100 and up to a cell and a quarter. Crescent and gibbous nights fall in between, and over the eight nights of a cycle the penalty averages what it was. Daytime, homing weapons and the other exemptions are unchanged.

The moon on the HUD clock is the one that counts, and every machine in a match sees the same moon. Games started before this release, including their saves, keep the old penalty on every night; maps without the day and night cycle (`[Weather] DayNight=no`) and the Classic and CnCNet rules are unchanged.
