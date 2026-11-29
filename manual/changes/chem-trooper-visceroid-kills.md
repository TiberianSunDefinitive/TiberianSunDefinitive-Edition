---
title: Let chem trooper kills turn infantry into visceroids
category: feature
release: 26.11.14
targets:
- type: key
  id: VisceroidChance
  scope: warheadtype
  effect: added
---

A warhead with `VisceroidChance=` above zero gives each infantry kill that percentage chance of leaving a baby visceroid on the victim's cell, owned by the neutral house like the one the Tiberium death leaves. Soldiers that Tiberium cannot kill, soldiers inside a building or transport, and scenarios with `TiberiumDeathToVisceroid=no` are spared. The default, `0`, changes nothing.

The Definitive ruleset sets `VisceroidChance=25` on the `Chemical` warhead, a first value to tune, and raises the chem trooper's `Speed` from 3 to 4, the Disc Thrower's. The Classic and CnCNet rulesets are unchanged. Saves do not carry the value.
