---
title: Lamps stay attached to 3D vehicles, walkers, aircraft and infantry
category: fix
release: 26.12.20
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

The headlights, taillights, specialty roof lights and position lights of vehicles, walkers, aircraft and infantry drawn as 3D models now stay attached to the parts that carry them and gather after object rendering on the same frame. They follow turning turrets, walking torsos and heads, soldiers looking around, pitched slopes and banking aircraft without one-frame lag or speed drift. The harvesters, the Stealth Tank, the Subterranean APC and the Mobile EMP, whose models have no lamps, light from the corners of their cab and frame, and the civilian cars and trains from their lenses. Rear lamps are weak and look level: they shine themselves and no longer paint red pools on the ground.
