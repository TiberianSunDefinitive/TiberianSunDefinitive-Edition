---
title: Add Horde Defence build limits, pay, tech steps and Send Now
category: feature
release: 0.2.5
targets:
- type: system
  id: production
  effect: changed
- type: format
  id: save-games
  effect: changed
---

In Horde Defence players build structures, infantry and harvesters only: every other vehicle, every aircraft, helipads, the MCV and every building that grants a super weapon are barred. Harvesting works as in any match. A player whose Construction Yard is gone builds nothing, and a Construction Yard cannot be sold. Clearing a level pays 300 credits plus 30 per level to every player still holding a yard. The players start at tech level 3, one higher after every third level cleared, up to the lobby's tech level. During a rest the Send Now command (Alt+N where the keyboard file leaves it free) marks a player ready; once every human player has pressed it the next level starts and each player is paid 15 credits per second saved. The tracker shows READY n/m.

The values are `WavePay=`, `WavePayPerLevel=`, `KillBountyPercent=` (0), `StartCreditsCap=` (0, off), `SkipPay=`, `TechStart=`, `TechEvery=`, `Vehicles=`, `VehiclesAllowed=`, `Aircraft=`, `SuperWeapons=` and `Barred=` in `[HordeDefence]` of `HORDE.INI`. Send Now is a new network event, so this version cannot play network matches with an earlier one.
