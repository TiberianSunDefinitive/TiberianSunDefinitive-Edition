---
title: The Civilian Armory grants veterancy to new units
category: feature
release: 0.2.0
targets:
- type: system
  id: veterancy
  effect: changed
---

A BuildingType with `GrantsVeterancy=<n>` (code default `0`) gives its owner's newly produced
trainable infantry, vehicles and aircraft `n` veterancy levels per copy owned, counted when the
factory finishes the unit and capped by `[General] GrantedVeterancyCap=` (code default `2`). One
level builds veterans and two build elites, so a third Armory adds nothing; the rank also stops at
`VeteranCap`. Orbital Drop dropship cargo counts as produced. The Definitive rules give the Civilian
Armory `GrantsVeterancy=1`, `Armory=no` and `TechBuilding=yes`, so infantry no longer enter it to be
promoted and it cannot be sold. The Classic and CnCNet rulesets keep the original Armory.
