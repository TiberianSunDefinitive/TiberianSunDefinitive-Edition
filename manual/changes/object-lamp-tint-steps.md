---
title: Finer lamp tint steps on objects
category: fix
release: 0.2.24
targets:
- type: key
  id: LightRedTint
  effect: changed
---

Vehicles, infantry, aircraft and structures take the colour of the light on
their cell in steps of 5 % per channel instead of 25 %. Under a coloured lamp
two neighbouring buildings no longer differ by a whole step, such as one Power
Plant drawn green-cyan beside a normal one, and an object's colour follows the
ground under it closely.
