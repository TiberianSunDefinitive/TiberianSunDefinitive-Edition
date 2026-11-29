---
title: Draw laser beams over the structures they cross
category: fix
release: 26.11.4
targets:
- type: system
  id: projectile-flight
  effect: changed
---

In the GPU world view a laser or railgun beam that passes in front of or above a structure is now drawn over it instead of under it. A beam still disappears behind a structure that stands well in front of it.
