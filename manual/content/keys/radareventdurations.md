---
key: RadarEventDurations
summary: The frames a radar event stays in play, one entry per event kind.
see_also: ["system:map-visibility", RadarEventVisibilityDurations, RadarEventSuppressionDistances]
when_omitted:
  kind: value
  value: "0,0,0,0,0,0"
---

Entries are positional: one per [radar event](/reference/enums/radar-event/) kind, in the order that page lists them, and an event indexes the list with its own kind. The timer is loaded on the frame the box stops turning rather than when the event is raised, so the sweep inward costs the event nothing. Entries are game frames, 900 to the game minute.

```ini title="rules.ini"
[General]
; combat, non-combat, drop zone, base attacked, harvester attacked, enemy sensed
RadarEventDurations=400,400,400,400,600,600
```

An event is deleted once this timer has run out and its box has stopped turning. Until then it stays in the list the suppression test scans, so for the three suppressible kinds the value also sets how long the event goes on swallowing later events of its kind through [`RadarEventSuppressionDistances`](/keys/radareventsuppressiondistances/) — including after [`RadarEventVisibilityDurations`](/keys/radareventvisibilitydurations/) has stopped it being drawn. An entry of zero or less is already expired when it is loaded, so that event is deleted on the frame it settles.

A list shorter than six entries repeats its last entry for the kinds past its end.
