---
title: Structure lamps light their buildings at night
category: feature
release: 0.2.15
targets:
- type: key
  id: Developer
  effect: changed
---

In the GPU world view every lamp found on a structure's art, including beacons and blinkers in its animations, now lights its own building and the ground around it. Faces turned toward the lamp are brighter, faces turned away stay darker, windows near a lamp glow more, and the building blocks the light behind it. An animated lamp's light moves with its frame and has a soft bloom. Lamps of neighbouring structures light a building from the side, and on a night map a faint moonlit rim keeps building outlines readable. `BuildingLamps` in the `[Developer]` section of `SUN.INI` scales the lamp light, the bloom and the rim; without the key they are at full strength.
