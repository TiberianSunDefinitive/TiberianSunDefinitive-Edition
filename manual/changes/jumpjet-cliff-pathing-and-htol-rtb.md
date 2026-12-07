---
title: Jumpjet cliff/tunnel pathing and automatic HTOL airstrip return
category: fix
release: 26.12.5
targets:
  - type: system
    id: movement-and-terrain
    effect: changed
  - type: system
    id: aircraft-operations
    effect: changed
---

Connects `MZONE_FLYER` routing across cliffs, makes move previews and group formations ignore ground elevation differences for flying jumpjet units outside ion storms, and prevents invalid move orders into tunnel mouths. `HTOL=yes` aircraft also return automatically to friendly `Airstrip=yes` docks when idle, ordered, or out of ammo, orbiting cleanly until a runway bay opens.
