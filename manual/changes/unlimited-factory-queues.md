---
title: Queue up to 100 infantry, vehicles and aircraft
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

Under the Definitive rules a queue of infantry, vehicles or aircraft takes 100
orders behind the object under construction (`MaximumQueuedObjects=100`). The
101st is refused with the scold sound. Every queue counts for itself.
Structures remain unqueued: a second structure order is refused while any
structure order is outstanding.
