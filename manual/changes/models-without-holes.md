---
title: 3D models no longer have holes
category: fix
release: 26.12.21
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

Thin walls, roofs, dishes and railings of 3D models were left out where the view met them from behind, so that you could look through a building. They are drawn from both sides now.
