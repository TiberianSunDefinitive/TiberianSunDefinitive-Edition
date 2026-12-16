---
key: HatchOpen
scope: delivered-start
label: Delivered start
summary: Frames from touch down until the first unit leaves its transport.
see_also: [TouchDown, SeatGap]
when_omitted:
  kind: unchanged
  note: Starts as `20` when the game starts. An omitted assignment keeps whatever the rules files read before it left.
---

Read from `[StartDelivery]`. Held between 0 and 300. The first unit of every player is out on frame [`TouchDown`](/keys/touchdown/) plus this value.
