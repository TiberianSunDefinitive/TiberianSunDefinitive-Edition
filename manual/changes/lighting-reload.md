---
title: Keep structure lights after a map reload
category: fix
release: 0.2.0
targets:
- type: key
  id: LightIntensity
  effect: changed
---

A map reload and a save load rebuild the enabled-light list and every cell
drawer from the lights that are still on, and hook each structure back to
the light it owns. The glow blob follows the structure's current cell rather
than the screen position recorded when it was first placed.
