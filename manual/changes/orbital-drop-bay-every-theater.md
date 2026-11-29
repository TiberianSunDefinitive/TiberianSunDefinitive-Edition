---
title: Show the Orbital Drop bay on every theater
category: fix
release: 0.2.0
targets:
- type: key
  id: NewTheater
  effect: changed
- type: system
  id: starting-forces
  effect: changed
---

A structure with `NewTheater=yes` whose art for the current theater is missing now draws its
temperate art, read from `TEMPERAT.MIX`, instead of drawing nothing. The Orbital Drop
Dropship Bay ships only temperate art (`GTDROP.SHP`), so on snow maps it was invisible and could
not be clicked; it now shows on every map.

In Orbital Drop the bay is now its owner's radar (`Radar=yes` in `DROPSHIP.INI`; nothing else in
the mode gives one), keeps its name in the tooltip for every player (`Nominal=yes`), and the
match opens with a message naming the bay and a radar ping on it.
