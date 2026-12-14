---
title: Shadows, bolts, wakes and ricochet smoke fixes
category: fix
release: 26.12.13
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

- Ground raised or lowered under shroud (craters, collapsed cliffs) no longer changes the cliff shadows and light shadows next to it until the player sees it. The heights read at the start of a match or a load stay in use under shroud.
- The harmless lightning of dry storms (Desert) and ion charge (Mutated) no longer strikes cells with a unit or structure on them, where it looked like a damaging bolt that did nothing.
- When a frame runs out of room for effects, a wake that has no shader ring is drawn with its classic sprite again instead of disappearing.
- The smoke puff of a bullet ricochet off a target above the ground (a jumpjet, a low aircraft) is drawn in front of the target again instead of being hidden behind it.
