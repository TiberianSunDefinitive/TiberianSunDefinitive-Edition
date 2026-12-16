---
title: Keep Horde Defence groups on their targets when several players defend
category: fix
release: 26.12.17
targets:
- type: key
  id: LeashCells
  effect: added
- type: key
  id: StuckSeconds
  effect: changed
- type: system
  id: target-selection
  effect: changed
---

With more than one defending player, horde soldiers and vehicles no longer all turn on one favourite target across the map. A horde unit leaves its group's march only for a player unit or structure within `LeashCells=` cells of itself (default 10, held between 1 and 100), and goes back to its group's target, or to the nearest player structure, once that target dies or leaves the leash. It still answers fire from further away. A unit far from the march is left alone unless a group passes it. A horde unit whose target has not lost strength in `StuckSeconds=` (a structure repaired as fast as it is hit) is treated as stuck: it is sent on, and removed if that happens again, so a level still ends. Engineers and medics no longer choose from the whole map either: an engineer sets out for the structure nearest to it that it can capture and takes another only when that one is gone or out of its reach, and a medic marches with its group and treats the wounded within `LeashCells=` cells. A medic with nobody to treat stays while an armed soldier of its group lives, and can be removed as stuck only after that. With a single defending player, Horde Defence plays as before.
