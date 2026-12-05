---
title: Light Tower modes
category: feature
release: 26.12.3
targets:
- type: command
  id: DeployObject
  effect: changed
- type: enum
  id: LightBehaviorType
  effect: changed
---

Clicking your own selected Light Tower, or pressing Deploy with it selected, steps its searchlight to the next mode: circle (the default: the beam turns round the tower and goes after the nearest enemy), sweep (it swings back and forth across the ground in front of the tower) and hold (it stays where it points). The tower's label shows the mode when it is not the default, for example "Light Tower (hold)". In sweep and hold the beam does not go after enemies by itself. The mode is kept in saved games and every player in a match sees the same.
