---
title: Campaign missions can capture the Civilian Array where their map allows it
category: fix
release: 0.2.34
targets:
- type: system
  id: capture
  effect: changed
- type: key
  id: Capturable
  effect: changed
---

In a campaign mission the Civilian Array is capturable only when the mission's own
rules set `Capturable=` for it, as in the original game. Nod mission 2's TV station
and the control stations of Firestorm GDI 4 and 9 and Nod 7 and 9 can be captured,
so those missions can be won. In the other missions it stays uncapturable.
Skirmish and multiplayer are unchanged.
