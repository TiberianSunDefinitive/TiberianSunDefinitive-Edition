---
title: Queue infantry, vehicles and aircraft without a length limit
category: feature
release: 0.2.0
targets:
- type: key
  id: MaximumQueuedObjects
  effect: changed
- type: system
  id: production
  effect: changed
---

Infantry, vehicle and aircraft factories accept as many queued orders as the
player places. Production used to refuse an order once `MaximumQueuedObjects`
entries were already waiting behind the object under construction. That
assignment is still parsed and stored, but production does not consult it.
Structures remain unqueued: a second structure order is refused while any
structure order is outstanding.
