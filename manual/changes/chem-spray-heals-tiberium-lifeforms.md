---
title: Let the chem spray heal Tiberium lifeforms
category: feature
release: 0.2.0
targets:
- type: key
  id: TiberiumFriendlyHeal
  scope: warheadtype
  effect: added
- type: format
  id: save-games
  effect: changed
---

A warhead with `TiberiumFriendlyHeal=` above zero heals, instead of damaging, any object that Tiberium heals or cannot hurt: a type with `TiberiumHeal=yes`, infantry with `TiberiumProof=yes`, or a veteran with either ability. The heal is that percentage of the damage the hit would have dealt after armor and distance falloff. It applies to every owner, enemies included. Infantry whose primary weapon carries such a warhead can be ordered onto a hurt friendly object of that kind with the heal cursor, heal such friends on their own while guarding, never pick an enemy of that kind as a target on their own, and do not fire back at one. The default, `0`, keeps the warhead's normal damage.

The Definitive ruleset sets `TiberiumFriendlyHeal=100%` on the chem spray's `Chemical` warhead and raises the `ChemSpray` and `EliteChemSpray` range to 4.25 cells, the flame tank's range. The Classic and CnCNet rulesets are unchanged. Saves carry the value. Saves made before it take the value from the ruleset they were played on.
