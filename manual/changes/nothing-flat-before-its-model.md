---
title: Nothing shows a flat picture before its 3D model
category: fix
release: 26.12.21
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

Structures, vehicles and other things that have a 3D model no longer appear as a flat picture for a moment and then change into the model. They are drawn once the model is there, which on most maps is before the match opens.
