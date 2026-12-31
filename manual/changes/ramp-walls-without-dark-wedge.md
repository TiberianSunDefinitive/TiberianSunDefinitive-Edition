---
title: Light the ground behind a ramp's wall like the ramp
category: fix
release: 26.12.21
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

An evenly dark triangle lay on the ground behind the end of every ramp wall, for that ground took the light of the wall's own cell, which slopes away from the sun.
