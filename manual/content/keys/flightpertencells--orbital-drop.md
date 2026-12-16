---
key: FlightPerTenCells
scope: orbital-drop
label: Orbital Drop
summary: Frames added to a tunnelling transport's time for every ten cells a dropship would fly.
see_also: [FlightBase]
when_omitted:
  kind: value
  value: "46"
---

Read from `[OrbitalDrop]`, held between 0 and 1000. The distance is measured from the point off the map where a dropship for the same landing place would start. For a landing 30 cells from it, the defaults give 135 + 138 = 273 frames from launch until the first unit is out.
