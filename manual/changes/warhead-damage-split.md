---
title: Let fast guns keep the damage of a slow gun's shot
category: feature
release: 0.2.1
targets:
- type: key
  id: DamageScale
  scope: warheadtype
  effect: added
- type: key
  id: DamageSplit
  scope: warheadtype
  effect: added
- type: format
  id: save-games
  effect: changed
---

A projectile hit with a warhead that sets `DamageScale=` counts its damage that many times through prone, veteran armor, house armor, the `Verses` armor table, distance falloff and the minimum of one point. With `DamageSplit=`, the hit then deals that result divided by the split, and the remainder is one more point with a chance of remainder in `DamageSplit`. A gun that fires N times as often with `DamageSplit=N` therefore deals the same damage over time as the slow gun against every armor, including targets where one small shot would round down to nothing or up to one point. Both keys default to `1`, which keeps whole points as before. They act on damage dealt through a projectile's explosion only, so a split warhead is not for ambient, sonic, particle or other direct damage.

A weapon whose warhead has `DamageSplit` above `1` also keeps two fractions that whole numbers would lose at its pace. Its rearm delay is `(ROF + 0..2)` times the house rate-of-fire bias, with the fraction as one more frame by chance, where other weapons add the `0..2` after the bias and drop the fraction. The anger its hit raises in a computer house keeps its fraction as one more point by chance. Both use the synchronized random generator.

The Definitive ruleset gives the Nod Attack Buggy a stream of fire: `RaiderCannon` fires every 4 game frames (`ROF=3`, was 55) with `Damage=2` and the `SAFine` warhead, a copy of `SA` with `DamageScale=20` and `DamageSplit=14`, so 14 shots deal what one 40-point shot did. The Classic and CnCNet rulesets are unchanged. Saves carry both keys; saves made before them load with both at `1`.
