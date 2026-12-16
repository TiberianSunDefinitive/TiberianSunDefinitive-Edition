---
key: SurfaceFrames
scope: orbital-drop
label: Orbital Drop
summary: How long a tunnelling transport takes from starting up until its first unit is out.
see_also: [FlightBase, FlightPerTenCells]
when_omitted:
  kind: value
  value: "130"
---

Read from `[OrbitalDrop]`, in frames, held between 0 and 1000. The transport starts to come up this long before the time that [`FlightBase`](/keys/flightbase/) and [`FlightPerTenCells`](/keys/flightpertencells/) give.
