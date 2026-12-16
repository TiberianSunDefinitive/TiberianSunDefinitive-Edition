---
key: TouchDown
scope: delivered-start
label: Delivered start
summary: Frames from the start of the match until every transport is down.
see_also: [HatchOpen, SeatGap]
when_omitted:
  kind: unchanged
  note: Starts as `200` when the game starts. An omitted assignment keeps whatever the rules files read before it left.
---

Read from `[StartDelivery]`. Held between 1 and 900. Every player's transport is due on this frame, whichever kind it is. A Sole Survivor player who comes back by transport has one sent this many frames, plus [`HatchOpen`](/keys/hatchopen/), before the wait ends, and a shorter `RespawnSeconds` wait is lengthened to fit.
