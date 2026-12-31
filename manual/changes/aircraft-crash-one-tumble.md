---
title: Shot-down aircraft fall in one spiral
category: fix
release: 26.12.21
targets:
- type: key
  id: VehicleDestruction
  effect: changed
---

With `[Video] VehicleDestruction` on, the original end-over-end tumble was drawn on top of the new crash spiral, often rolling the other way, which looked worst on an aircraft shot down while hovering. The spiral is now drawn alone. Where the aircraft falls and what it hits is unchanged.
