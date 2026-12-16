---
title: Structures and units beside a bright lamp no longer turn white
category: fix
release: 26.12.17
targets:
- type: key
  id: LightIntensity
  effect: changed
---

A structure, unit or animation standing in a lamp's pool took the lamp's tint as extra brightness, so the sensor arrays of GDI mission 5 and the lamp posts around them were drawn at about twice their proper light. A lamp now colours what stands in it without brightening it that way. The pool on the ground looks as before.
