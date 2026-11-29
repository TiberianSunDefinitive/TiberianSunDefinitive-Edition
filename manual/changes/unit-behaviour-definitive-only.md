---
title: Keep the added unit behaviour out of the Classic and CnCNet rules
category: fix
release: 0.2.2
targets:
- type: system
  id: target-selection
  effect: changed
---

Unit behaviour added for the Definitive rules ran under every ruleset. Each change now has a
`[General]` key whose code default is the original game, and only the Definitive rules turn it
on: `GuardLeash`, `ApproachGiveUpFrames` (0), `ApproachReplanChase`, `PlayerAttackKeepsTarget`,
`HealerEscort`, `HoverMoveWhileTurning`, `JumpjetHoldsNearStructures`, `HealerGuardRange` (2),
`PathBlockageEarlyStart`, `AircraftAirToAir`, `StreamNeedsClearGround`, `SAMTracksWhileTurning`,
`AnticipateGates`, `NightAccuracyPenalty` (0), `HarvesterAutoSeek`, `HarvesterQueuePenalty` (0),
`HarvesterUnloadTime` (0), and `[CombatDamage] AirToAirDamage` (100). King of the Hill keeps the
guard post in every ruleset. The stealth test of target scans, and the skirmish reveal of moving
enemies, follow the ruleset. Under the Classic and CnCNet rules units guard, chase, give up,
fight aircraft, harvest and aim as in the original game. A loaded save takes the keys from the
ruleset it was played on.
