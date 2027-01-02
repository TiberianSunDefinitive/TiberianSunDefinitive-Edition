---
title: Artillery uses the configured gravity and firing range
category: fix
release: 26.12.21
targets:
- type: system
  id: projectile-flight
  effect: changed
---

Artillery backs out of minimum range and accounts for gravity when aiming at distant targets. Steep shots that cross the ground detonate at the surface.
