---
title: Hide stealth from houses that do not own it
category: fix
release: 0.2.0
targets:
- type: system
  id: cloaking
  effect: changed
---

A fully hidden vehicle, infantryman, aircraft, or structure is not drawn,
plotted on the radar, or clicked by a house that does not own it and is not
allied to it. The fade in both directions is still drawn, so entering or
leaving cloaking cover and uncloaking to fire are visible. Sensor coverage
still lets that house target a fully hidden object without drawing it.
