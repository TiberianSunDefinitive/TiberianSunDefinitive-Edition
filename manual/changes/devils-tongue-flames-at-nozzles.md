---
title: Devil's Tongue flame particles launch cleanly from its side nozzles
category: fix
release: 26.11.27
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

Flame particles in the GPU world view now project directly at their world height without extra vertical sprite lift, and Devil's Tongue flames spawn from both front-side nozzle positions (`SUBTANK`) at every facing before merging into the weapon stream.
