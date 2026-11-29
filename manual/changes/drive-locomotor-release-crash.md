---
title: Fix a crash when a vehicle or infantry finishes a cell
category: fix
release: 0.2.38
targets:
- type: system
  id: movement-and-terrain
  effect: changed
---

A drive or walk locomotor kept running after the end-of-cell processing of its unit had ended a
piggyback and released it, which wrote to freed memory and crashed the game in
`DriveLocomotionClass::While_Moving`. The locomotor now holds its own reference while it moves
and stops processing once the unit has let go of it.
