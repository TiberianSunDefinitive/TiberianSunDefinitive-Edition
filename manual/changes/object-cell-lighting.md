---
title: Apply cell lighting tints to objects
category: fix
release: 0.2.0
targets:
- type: key
  id: LightIntensity
  effect: changed
- type: key
  id: LightRedTint
  effect: changed
---

Vehicles, infantry, aircraft, and structures draw through a house-color
converter tinted to the lighting of the cell they stand on, so a lamp that
colors the ground colors them as well.
