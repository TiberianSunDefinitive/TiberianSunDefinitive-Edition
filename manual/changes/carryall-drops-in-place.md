---
title: A carryall told to drop its vehicle where it is drops it
category: fix
release: 26.12.13
targets:
- type: system
  id: aircraft-operations
  effect: changed
---

A carryall holding a vehicle that was told to unload with no landing zone (the player clicking the carryall itself, or a computer carryall with no team) hovered for good, switching between looking for a landing zone and landing. It now sets the vehicle down where it is, as it did in 26.12.11. A carryall whose landing zone is blocked still looks for another. This changes the simulation.
