---
key: IronCurtainDuration
scope: global-rules
summary: "Duration in simulation frames that Iron Curtain protection lasts on an affected object."
when_omitted:
  kind: value
  value: "675"
---

Specifies how many frames an object protected by the Iron Curtain blocks positive unforced damage. Negative values clamp to `0`. Existing protection timers are extended only when the requested duration exceeds the remaining time.
