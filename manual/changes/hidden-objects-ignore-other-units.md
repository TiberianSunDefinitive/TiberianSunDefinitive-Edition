---
title: Show hidden objects no longer marks units behind other units
category: fix
release: 26.12.21
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

With "Show hidden objects" turned on, a vehicle or soldier standing behind another unit was outlined as though hidden behind cover. The option now marks only units hidden behind structures, trees, bridges or higher terrain, and leaves units behind other units unmarked.
