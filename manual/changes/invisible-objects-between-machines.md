---
title: Treat invisible objects alike on every machine
category: fix
release: 26.12.20
targets:
- type: key
  id: Invisible
  effect: changed
- type: key
  id: MoveFlash
  effect: changed
- type: key
  id: YSortAdjust
  effect: changed
---

In a match between several machines, an object with `Invisible=yes` is out of sight for every house but its own on all of them, so every machine decides alike whether it is shot at. The marker of a move order touches nothing the machines share: it leaves the `YSortAdjust` of its animation type alone, and a map's own `MoveFlash` counts in missions and skirmishes only.
