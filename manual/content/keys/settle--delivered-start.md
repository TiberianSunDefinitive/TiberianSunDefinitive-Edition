---
key: Settle
scope: delivered-start
label: Delivered start
summary: Frames from the last unit out until the transports leave.
see_also: [SeatGap, GatherLimit]
when_omitted:
  kind: unchanged
  note: Starts as `20` when the game starts. An omitted assignment keeps whatever the rules files read before it left.
---

Read from `[StartDelivery]`. Held between 0 and 300. The wait is counted from the last unit of the largest army, so all transports leave together. Orders can open from that frame on, once every unit stands on its own starting position.
