---
key: RadarEventVisibilityDurations
summary: The frames a settled radar event stays drawn, one entry per event kind.
see_also: ["system:map-visibility", RadarEventDurations]
when_omitted:
  kind: value
  value: "0,0,0,0,0,0"
---

Entries are positional: one per [radar event](/reference/enums/radar-event/) kind, in the order that page lists them, and an event indexes the list with its own kind. The timer is loaded on the frame the box stops turning and covers only the settled marker; the sweep inward is drawn whatever this list says. Entries are game frames, 900 to the game minute.

Expiry does not retire the event. It stops updating and stops being drawn, but it stays in play — and in the scan that [`RadarEventSuppressionDistances`](/keys/radareventsuppressiondistances/) drives — until [`RadarEventDurations`](/keys/radareventdurations/) runs out too. When the duration is the shorter of the two the event is deleted first and the rest of this timer never shows, so the marker is drawn for whichever of the two is smaller.

A list shorter than six entries repeats its last entry for the kinds past its end.
