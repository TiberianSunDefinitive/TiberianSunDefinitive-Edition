---
title: Building exists event counts placed structures only
category: fix
release: 26.12.18
targets:
  - type: event
    id: TEVENT_BUILDING_EXISTS
    effect: changed
---

The `TEVENT_BUILDING_EXISTS` trigger event checks the house's active placed building count (`ABQuantity`) rather than `BQuantity`. Structures under construction or awaiting placement do not satisfy the event until placed on the map, and structures marked `Insignificant=yes` stay excluded.
