---
title: The Field Artillery's barrel no longer turns on its own
category: fix
release: 26.12.13
targets:
- type: key
  id: LockTurret
  effect: added
---

`LockTurret=yes` on a vehicle with `Turret=yes` keeps its turret over the hull: the whole vehicle turns to aim, as a vehicle without a turret does. The Field Artillery from the Abandoned War Factory uses it, so its barrel no longer swings round independently of the carriage while it drives or aims.
