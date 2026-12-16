---
key: FlightBase
scope: orbital-drop
label: Orbital Drop
summary: Frames a tunnelling transport takes from launch to its first unit, before distance is added.
see_also: [FlightPerTenCells, SurfaceFrames, Dropship]
when_omitted:
  kind: value
  value: "135"
---

Read from `[OrbitalDrop]`, held between 0 and 1000. A tunnelling transport has no flight, so it is given the time a dropship would need: this value, plus [`FlightPerTenCells`](/keys/flightpertencells/) for the distance. A flying transport is not affected.
