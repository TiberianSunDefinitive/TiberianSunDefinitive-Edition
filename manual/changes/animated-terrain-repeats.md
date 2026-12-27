---
title: Play the artwork of animated terrain again and again
category: fix
release: 26.12.20
targets:
- type: key
  id: IsAnimated
  effect: changed
- type: key
  id: AnimationProbability
  effect: changed
---

An `IsAnimated=yes` terrain object that spawns no Tiberium played its artwork once, showed its shadow frames as its body and then vanished. It now returns to its first frame where the shadow frames begin and starts again by the same `AnimationProbability` as a Tiberium tree; at `1` or more it plays without a break. No terrain type of the original game is animated without spawning Tiberium.
