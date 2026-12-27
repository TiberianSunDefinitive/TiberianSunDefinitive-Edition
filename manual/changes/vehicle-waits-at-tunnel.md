---
title: Let a vehicle that had to wait enter its tunnel
category: fix
release: 26.12.20
targets:
- type: system
  id: movement-and-terrain
  effect: changed
---

A vehicle that gave up a turn because another unit stood in its way, and then stood in front of a tunnel, could stay there for good or land at the corner of the map. It now drives into the tunnel.
