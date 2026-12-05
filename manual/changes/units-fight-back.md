---
title: Player units fight back whenever they are free to
category: fix
release: 26.12.1
targets:
- type: command
  id: GuardObject
  effect: changed
- type: system
  id: target-selection
  effect: changed
- type: key
  id: PlayerReturnFire
  effect: changed
---

A player's armed vehicle or soldier that is hit now answers the shooter whenever it is free to: on guard, area guard, attack-move or holding a spot, just after a move order ends, and while it is busy with a target it cannot reach. On guard or aggressive it goes after a shooter at any distance, so artillery and rocket fire from beyond its sight is answered. Hold ground, and a unit the map placed on its stay-still (Sticky) mission, answers only a shooter in weapon range, without leaving its spot, and hold fire never answers. A unit carrying out a move, or firing on a target it was ordered to attack or that is in range, keeps to it. Harvesters and unarmed units are unchanged.
