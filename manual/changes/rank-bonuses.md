---
title: Veteran and Elite ranks give real bonuses
category: balance
release: 26.12.13
targets:
- type: system
  id: veterancy
  effect: changed
- type: key
  id: RankBonuses
  effect: added
- type: key
  id: VeteranBonuses
  effect: added
- type: key
  id: EliteBonuses
  effect: added
- type: key
  id: GrantedVeterancyCap
  effect: changed
- type: key
  id: RankBonusesGrantedVeterancyCap
  effect: added
- type: key
  id: InfantryVeteranBonuses
  effect: added
- type: key
  id: VehicleVeteranBonuses
  effect: added
- type: key
  id: AircraftVeteranBonuses
  effect: added
- type: key
  id: BuildingVeteranBonuses
  effect: added
- type: key
  id: InfantryEliteBonuses
  effect: added
- type: key
  id: VehicleEliteBonuses
  effect: added
- type: key
  id: AircraftEliteBonuses
  effect: added
- type: key
  id: BuildingEliteBonuses
  effect: added
---

Under the Definitive rules a rank used to give only its mark and, for some units, an elite weapon. Now
every unit that can earn a rank gains Yuri's Revenge-style bonuses: a Veteran deals 10 percent more
damage, takes damage divided by 1.5 and moves 20 percent faster; an Elite also reloads in 0.6 of the
time and repairs itself up to half health. Aircraft skip speed and self-repair, harvesters only get
tougher. The bonuses apply in skirmish, multiplayer and the campaign, to the computer's units as well;
Horde Defence plays without them. `[General] RankBonuses=no` in the rules switches them off.

With the bonuses on, the Civilian Armory makes new units Elite only when three are held; one or two make them Veteran
(`RankBonusesGrantedVeterancyCap=3`). Where the bonuses are off, in Horde Defence or with `RankBonuses=no`, two
Armories make Elite as before.

A weapon that deals less than 10 damage per shot gains nothing from the Veteran's +10 percent.

A saved game keeps the bonuses (or their absence) and the Armory rule it was played with. Recordings made before this change in which ranked
units fight play out differently unless `RankBonuses=no` is set.
