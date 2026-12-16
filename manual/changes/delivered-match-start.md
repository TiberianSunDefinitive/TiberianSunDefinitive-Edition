---
title: Starting units arrive by transport
category: feature
release: 26.12.17
targets:
- type: system
  id: starting-forces
  effect: changed
- type: format
  id: save-games
  effect: changed
- type: key
  id: Enabled
  scope: delivered-start
  effect: added
- type: key
  id: FlightCells
  effect: added
- type: key
  id: GDITransport
  effect: added
- type: key
  id: GatherLimit
  effect: added
- type: key
  id: HatchOpen
  effect: added
- type: key
  id: NodTransport
  effect: added
- type: key
  id: SeatGap
  effect: added
- type: key
  id: Settle
  effect: added
- type: key
  id: SurfaceFrames
  effect: added
- type: key
  id: TouchDown
  effect: added
---

In a skirmish or network match the starting units no longer stand on the map when it begins. A dropship brings each GDI player's units and a Montauk each Nod player's, then they leave. Every transport is down by the same frame, and the first unit of every player leaves on the same frame, then the second, and so on at a fixed interval. The times come from one timetable and never from how a flight or a landing went: a unit that finds no room beside its transport appears at its own starting position on that same frame, or as near to it as there is room. Construction vehicles leave first, then vehicles, then infantry.

The match opens with the announcement "Establishing battlefield control. Stand by." Until every player's last unit stands on its own starting position nobody can give orders, nothing can be damaged, the match clock stands still and computer players wait. Then orders open for everybody on the same frame. Units still stuck in a crowd `GatherLimit` frames after the last one is out are set on their positions, so everybody always starts in place. The transports leave together once the largest army is out. A starting position with no level ground for a transport gets its units on the same timetable without one.

The feature belongs to the Definitive ruleset and is off unless its rules turn it on with `Enabled=yes` in `[StartDelivery]`. The same section names the transports (`GDITransport`, `NodTransport`) and sets the timetable in frames: `TouchDown`, `HatchOpen`, `SeatGap`, `Settle` and `GatherLimit`. `SurfaceFrames` is how long before touch down a tunnelling transport starts to surface, and `FlightCells` how far out a flying one appears. Campaigns, Capture the Flag, Land Rush, Disc Arena, Horde and Orbital Drop keep their own starts.

Sole Survivor opens the same way, one transport for each survivor. With `RespawnSeconds` a transport also brings every player back. It is called in time for the survivor to step out on the frame the wait ends; a wait shorter than `TouchDown` and `HatchOpen` together is lengthened to them. With no room for a transport the survivor appears without one on that same frame. In this mode a transport cannot be hurt or aimed at, and counts neither as a kill nor as a survivor.

Saves carry the state of the delivery; saves made before it load with none running.
