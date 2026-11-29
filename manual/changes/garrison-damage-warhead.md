---
title: Let flame and chemical warheads hurt garrison occupants
category: feature
release: 0.2.15
targets:
- type: key
  id: GarrisonDamage
  scope: warheadtype
  effect: added
- type: format
  id: save-games
  effect: changed
---

A warhead with `GarrisonDamage=` above zero also hurts every soldier inside a garrisoned building it hits, by that percentage of the hit's raw damage taken through the soldier's own armor, house armor and veteran armor (at least one point a hit). A soldier it kills is removed and credited to the attacker; a building it empties turns neutral, as after an assault. A warhead that also has `TiberiumFriendlyHeal=` heals occupants that Tiberium heals instead. The default, `0`, leaves occupants untouched.

The Definitive ruleset sets `GarrisonDamage=20%` on `Fire` and `50%` on `Chemical`; sonic and artillery warheads stay at 0. Flame particles of such a warhead now pass the unit that fired them as the attacker, so their kills are credited. The Classic and CnCNet rulesets are unchanged. Saves carry the value; older saves take it from the ruleset they were played on.
