---
title: Snap structure lights on and off with the ground
category: fix
release: 0.2.0
targets:
- type: key
  id: LightIntensity
  effect: changed
---

A structure light rebuilds the ground it reaches when it turns on or off,
rather than draining a delayed queue. Tiles always draw at the brightness
already computed for the cell, so an unmapped cell does not sit at ambient
and then jump when it is revealed. An alpha glow whose owner has gone is
not blended.
