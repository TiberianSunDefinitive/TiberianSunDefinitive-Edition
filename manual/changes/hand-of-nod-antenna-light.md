---
title: Hand of Nod antenna lamps light the ground half as much, without flicker
category: fix
release: 26.12.14
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

The two lamps on the Hand of Nod's antenna each threw a light on the ground from the same spot at the antenna's foot, so
the ground there took their light twice, and it switched on and off with the lamps right round the lower one, which then
seemed to flicker more than the top one. The antenna now lights the ground with one steady light at half of what the
two lamps threw together. The lamps themselves blink as before, and no other structure's lamps change. The share is
listed in `StructureGroundLightShares` in `code/structlight_overrides.h`.
