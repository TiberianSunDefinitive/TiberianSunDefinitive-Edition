---
title: Make the deployed limpet a proximity mine with an EM burst
category: feature
release: 0.2.0
targets:
- type: system
  id: emp-pulse
  effect: changed
- type: format
  id: save-games
  effect: changed
---

A limpet mine structure (`IsLimpetMine=yes`) with `ProximityMine=yes` never latches onto a vehicle. It detonates when a vehicle or soldier of a house that is not allied to its owner comes within `ProximityMineRange` cells of it on the ground; aircraft, jump-jet infantry in the air, units underground or in a tunnel, and units on a bridge do not set it off, nor does another player's unit during a game mode's truce, and cloaked units do. The blast is the mine's `Primary` weapon, or 300 damage with the C4 warhead when that weapon is the latch weapon, and it is followed by an EM pulse of `ProximityMineEMPRadius` cells lasting `ProximityMineEMPDuration` frames. The pulse treats everything in its radius as the EM Pulse cannon does, the owner's units included, and destroys other limpet mines it covers. Computer players lay these mines on the approach to their base. The code defaults are `no`, 1.5, 2 and 90; the Definitive rules set `ProximityMine=yes` on `DLIMPET`. The Classic and CnCNet rulesets keep the original drone, which latches on, slows the vehicle and shares its sight with the drone's owner. So does the campaign, where `ProximityMine` is never applied, because its missions wait on the "limped" trigger event. Saves carry the keys; older saves take them from the ruleset they were played on.
