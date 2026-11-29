---
title: Let walls block ground units' sight
category: feature
release: 0.2.14
targets:
- type: system
  id: map-visibility
  effect: changed
---

With `WallsBlockSight=yes` (`[General]`; code default no; the Definitive rules set yes), a vehicle or
soldier on the ground does not reveal cells behind a wall section, for the player's shroud and for the
computer players' sight alike. Aircraft and types with `SeesOverWalls=yes` see past walls; the
Definitive rules give it to artillery (Artillery, Juggernaut, Field Artillery) and heroes (Mammoth
Mk. II, Cyborg Commando, Ghost Stalker, Umagon).

Inside the range of a powered sensor array of the viewer's house or an ally, walls block nothing.
`SensorArrayReveal=yes` also reveals the ground in an array's range to its owner (code default no;
Definitive yes), and `SensorArrayAccuracy=` cuts the aim error of shots fired from inside a friendly
array's range by that percent (code default 0; Definitive 25).
