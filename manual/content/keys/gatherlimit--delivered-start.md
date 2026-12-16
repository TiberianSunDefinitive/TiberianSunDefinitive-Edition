---
key: GatherLimit
scope: delivered-start
label: Delivered start
summary: The longest that orders wait for starting units still on the way to their positions.
see_also: [Settle]
when_omitted:
  kind: unchanged
  note: Starts as `240` when the game starts. An omitted assignment keeps whatever the rules files read before it left.
---

Read from `[StartDelivery]`. Frames, held between 0 and 3000, counted from the frame the transports leave. Orders open for everybody as soon as every starting unit is in place. Units still under way when the limit runs out are set on their positions, and orders open then.
