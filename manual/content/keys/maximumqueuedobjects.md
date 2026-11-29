---
key: MaximumQueuedObjects
summary: Parsed value that the engine never uses.
no_effect: true
see_also: ["system:production"]
when_omitted:
  kind: value
  value: "5"
---

The assignment is read and stored, and a save carries it. Nothing in production consults the value. Infantry, vehicle and aircraft orders queue without a length limit; structures are still never queued. [The queue](/systems/production/#the-queue) covers what a second structure order does instead.
