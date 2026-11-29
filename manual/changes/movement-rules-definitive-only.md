---
title: Keep the Definitive movement changes out of the Classic and CnCNet rules
category: fix
release: 0.2.1
targets:
- type: system
  id: movement-and-terrain
  effect: changed
- type: system
  id: target-selection
  effect: changed
---

`[General] ContinuousDestinationCheck`, `InstantStraightTrackStop` and `PreserveGlideOnFire`
now default to `no`, and every match starts from that default, so only a ruleset that sets
them turns them on. Two behaviours that ran on every ruleset now have keys of their own,
also off by default: `VehicleFireOnMove=yes` lets a player's armed vehicle on a move order
engage enemies that come into weapon range and gives every vehicle's shot fired on the move
the `MovingFireScatter` and `MovingFireMissChance` aim error, and `MoveDropsTarget=yes` makes
it drop a target that leaves that range instead of chasing it. The Definitive rules set all five, so play
there is unchanged; the Classic and CnCNet rules now move and fire as the original game. A
loaded save takes these keys from the ruleset it was played on.
