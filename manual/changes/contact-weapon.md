---
title: Add contact weapons, and crusher rollers for the Devil's Tongue
category: feature
release: 26.12.20
targets:
- type: system
  id: target-selection
  effect: changed
- type: system
  id: firing-geometry
  effect: changed
---

A vehicle type with an independent third weapon (`Tertiary=`, `TertiaryIndependent=yes`) can set `TertiaryWhileMoving=yes` (default no). The weapon is then a contact weapon on the nose. It works by itself on the enemy the hull touches or nearly touches inside `TertiaryArc=`: while the vehicle stands, drives, or fires its main weapon's stream, and while a burrowing vehicle levels out at the surface. It is still while the vehicle turns to dig, digs in, sinks, travels underground, rises, or is cloaked, and it never uncloaks the vehicle.

Reach is measured between centres, and to the nearest footprint cell of a structure, so a structure's size does not change it. A target more than one and a half height levels above or below is out of reach. When the vehicle's own order target is in reach, the weapon takes that first, and leaves another target for it. It also leaves a structure for a vehicle or soldier that comes into reach.

`TertiaryChewsWalls=` lists the wall overlays a contact weapon may also work on, straight ahead, when nothing better is in reach (default none). Only an enemy's walls count: own, allied, ownerless and, outside the campaign, bystander walls are left alone. The warhead needs no `Wall=yes`, and each hit counts eight times against such a wall, so that a stream of light hits brings it down in about a second. Structures that are part of a wall (`LaserFence=yes`, `LaserFencePost=yes` and `FirestormWall=yes`) are never harmed by a contact weapon, neither as its target nor beside one. Gates are ordinary structures.

The Devil's Tongue (`SUBTANK`) uses both keys for its crusher rollers. Of all walls they shred only sandbags (`TertiaryChewsWalls=GASAND`). Other vehicles are unchanged.

Both keys are kept in saves (save format 0x000266); older saves load without them.
