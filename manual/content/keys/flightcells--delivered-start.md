---
key: FlightCells
scope: delivered-start
label: Delivered start
summary: How many cells away a flying transport first appears.
see_also: [TouchDown]
when_omitted:
  kind: unchanged
  note: Starts as `14` when the game starts. An omitted assignment keeps whatever the rules files read before it left.
---

Read from `[StartDelivery]`. Held between 3 and 60. The transport appears up to this far from its landing cell on a cardinal side toward the starting position so its rear hatch faces it, falling back to the remaining cardinal sides in order from the landing cell (breaking ties north, west, east, south) when none of those fits on the playfield. It does not change when the transport is due, which [`TouchDown`](/keys/touchdown/) sets.
