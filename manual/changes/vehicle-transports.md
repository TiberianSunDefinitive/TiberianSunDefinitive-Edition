---
title: Let transports carry vehicles
category: feature
release: 26.12.17
targets:
- type: key
  id: IsVehicleTransport
  effect: added
- type: key
  id: SizeLimit
  effect: added
- type: key
  id: Size
  effect: added
  scope: aircrafttype
- type: key
  id: Passengers
  effect: changed
- type: system
  id: transports
  effect: added
- type: format
  id: save-games
  effect: changed
credit:
- ZivDero
- Rampastring
---

`IsVehicleTransport=yes` in a vehicle transport's section of `rules.ini` lets the transport carry vehicles as well as infantry. A vehicle ordered onto a transport that is busy taking another passenger waits beside it, and one that no longer fits when it arrives drives off the transport's cell.

A transport's `Passengers=` is now its total room, and each passenger takes up as much of it as its own `Size=`. A transport also refuses any passenger whose `Size=` is larger than the transport's `SizeLimit=`. Both keys default to 1, so a ruleset that sets neither keeps the passenger counts it had. The team script lines Load onto Transport and Wait till fully loaded count room the same way.

A vehicle unloaded from a transport with `IsVehicleTransport=yes` stops at the center of its cell. When a transport with `IsVehicleTransport=yes` is destroyed, a vehicle passenger can escape as infantry can, if it can enter the cell the transport stood on; each escaping passenger faces the way the transport faced, and a computer player's passenger joins the transport's team or hunts. A computer team loading at a transport with `IsVehicleTransport=yes` has its vehicles tested for size. Transports without the key unload, lose and load their passengers as before.

Saves carry the three keys from save format 0x000254. Older saves still load, with the default of each key; a game saved by this version does not load in an earlier one. Every player in a network game needs this version.
