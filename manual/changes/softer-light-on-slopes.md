---
title: Lamps and explosions light slopes more evenly
category: fix
release: 26.12.21
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

The pool of light of a lamp or an explosion on a slope no longer breaks up into dark patches: the fine relief of the ground
counts less there. The slope itself still turns toward the light or away from it, and daylight is unchanged.
