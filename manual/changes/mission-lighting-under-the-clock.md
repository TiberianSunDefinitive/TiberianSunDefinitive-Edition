---
title: Keep a map's own lighting under the day-night clock
category: fix
release: 26.12.1
targets:
- type: system
  id: ion-storms
  effect: changed
---

A map with a coloured `[Lighting]` tint now keeps its own lighting under the day-night clock. The
map's ambient and tint are the light of one hour, read from the lighting itself: a warm map is an
evening (18:00 when it is dark, 16:30 otherwise), a dark or cool one a night at 21:00. The clock starts
at that hour, so a mission opens as the original game showed it, such as the amber evening of GDI 1.
Every other hour moves that light by the hour table's change from the start hour, keeping at least
half of the map's own colour, so a coloured mission keeps its undertone at night and by day. Weather
darkens and tints on top as before. Maps with neutral lighting look as they did.

A trigger that sets the ambient light no longer moves the clock. Missions such as GDI 3 used to jump
from 16:30 to 21:00 a few seconds after the start; the clock now runs on, and the trigger's light
becomes the light of the hour it fired at. Saves made before this change keep the earlier behaviour.
