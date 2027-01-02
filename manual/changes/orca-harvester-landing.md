---
title: Orca Harvesters land clear of the platform tower
category: fix
release: 26.12.21
targets:
- type: system
  id: aircraft-operations
  effect: changed
---

Orca Harvesters approach the pad from open water and descend onto it. Unloading follows `HarvesterUnloadTime`, and removing a newly perched harvester no longer leaves a reference in the ground cell.
