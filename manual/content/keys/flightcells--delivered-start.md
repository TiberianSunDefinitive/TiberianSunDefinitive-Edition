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

Read from `[StartDelivery]`. Held between 3 and 60. The transport appears this far from its landing place to the north, west, east or south, on the first of those sides that is on the map, or nearer when none is. It does not change when the transport is due, which [`TouchDown`](/keys/touchdown/) sets.
