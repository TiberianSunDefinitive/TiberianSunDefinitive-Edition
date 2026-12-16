---
key: NodTransport
scope: delivered-start
label: Delivered start
summary: The transport that brings a Nod player's starting units.
see_also: [GDITransport, SurfaceFrames, FlightCells]
when_omitted:
  kind: unchanged
  note: Starts as `MNTK` when the game starts. An omitted assignment keeps whatever the rules files read before it left.
---

Read from `[StartDelivery]`. The type that delivers the units of a Nod player. It names an aircraft or a vehicle type that a support power also uses as its transport; with any other name the units appear on the same timetable without a transport.
