---
title: Keep a mission's scripted lighting under the day-night clock
category: fix
release: 0.2.13
targets:
- type: system
  id: ion-storms
  effect: changed
---

Under the day-night clock a trigger that sets the ambient light now keeps its effect instead of being undone a few seconds later. The clock moves to an hour that matches the new lighting, night for a dark setting, dusk for a warm one, or stays where it is when it already matches, and the map's daylight is rescaled so that the hour gives the trigger's light. The day then goes on from there. A mission without such triggers starts at the hour its own lighting suggests, as skirmish maps do.
