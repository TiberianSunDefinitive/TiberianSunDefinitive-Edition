---
title: Keep a match going when a single meteor falls
category: fix
release: 26.12.20
targets:
- type: action
  id: TACTION_METEOR_IMPACT
  effect: changed
- type: key
  id: Spawns
  scope: voxelanimtype
  effect: changed
- type: key
  id: BarrelDebris
  effect: changed
---

A network match goes on when debris appears that belongs to no house: a single meteor from a map's trigger, the pieces a meteor breaks into, or the debris of a barrel. Before, the match ended on every machine on the shipped Tiberium Garden multiplayer map when the first single meteor fell.
