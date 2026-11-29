---
title: Let hover-attack aircraft fire while moving
category: feature
release: 0.2.0
targets:
- type: system
  id: aircraft-operations
  effect: changed
---

With `[General] AircraftFireWhileMoving=yes`, aircraft that attack from a hover
(homing or invisible projectiles, such as the Orca Fighter, Harpy and Banshee)
fire while flying to their attack position instead of waiting to stop. A shot
on the move needs the target in range, at least 2 cells away and no more than
90 degrees off the flight heading; otherwise the aircraft stops and fires as
before. The code default is `no`; the Definitive rules turn it on. An aircraft
type opts out with `FireWhileMoving=no`. Strafing aircraft are unchanged.
