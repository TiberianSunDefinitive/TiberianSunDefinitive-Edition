---
key: SeatGap
scope: delivered-start
label: Delivered start
summary: Frames between one starting unit leaving a transport and the next.
see_also: [HatchOpen, Settle]
when_omitted:
  kind: unchanged
  note: Starts as `10` when the game starts. An omitted assignment keeps whatever the rules files read before it left.
---

Read from `[StartDelivery]`. Held between 1 and 100. All players' transports unload in step, so the nth unit of every player is out on the same frame.
