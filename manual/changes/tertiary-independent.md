---
title: Let the third weapon act as an automated turret
category: feature
release: 26.11.12
targets:
- type: system
  id: target-selection
  effect: changed
- type: system
  id: firing-geometry
  effect: changed
---

A vehicle type with `Tertiary=` can set `TertiaryIndependent=yes` (default no). The third weapon then keeps a target of its own, apart from the vehicle's order target, and fires on its own rearm timer whatever the vehicle is doing: driving, attacking something else with the main weapons, guarding or idle. It never turns or moves the vehicle and never changes its mission or order target, and it cannot be selected or ordered. With `no`, the third weapon behaves as before.

The turret picks the best enemy it can damage inside its own range with the engine's usual target evaluation, scanning every 8 to 11 frames (the delay differs by unit), and never fires at what its projectile cannot hit. It drops the target when it dies, cloaks, leaves range, becomes an ally or leaves the turret's arc. It obeys Hold Fire, and it stays silent while the vehicle is stunned, deactivated, deploying or inside a transport. Computer-owned vehicles use it too.

`TertiaryArc=` (degrees, 1 to 360, default 360) limits the turret to an arc centred on the body facing; a weapon with `OmniFire=yes` ignores it. The shot leaves from `TertiaryFireFLH=` and flies straight at the turret's own target.

The turret's target and scan timer are kept in saves (save format 0x00023A) and in the checksum.
