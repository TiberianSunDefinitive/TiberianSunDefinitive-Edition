---
title: Harvesters load and unload visibly again
category: fix
release: 26.12.21
targets:
- type: system
  id: rendering
  effect: changed
---

At a refinery drawn as a 3D model the loader takes the tank off the harvester, draws it in, and puts it back when it is empty, as the refinery's animation of 1999 showed. In the field the rake of a harvester drawn as a 3D model moves twice as far, and the ore it stirs up is at the rake instead of under the truck.
