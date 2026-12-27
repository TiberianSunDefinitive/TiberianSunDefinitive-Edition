---
title: Add Pacific Northwest small civilian airport RMG lane
category: feature
release: 26.12.20
targets:
- type: format
  id: theater-control
  effect: changed
- type: system
  id: map-generation
  effect: changed
---

Random maps whose theater control file enables `[Airports]` can now place British Columbia regional civilian airfields in three archetypes: municipal airfields, valley bush strips, and closed evacuated strips with Jersey-barrier throat blockades.

Runway, taxiway, and poured-concrete apron tile sets (`APRWY`, `APTXY`, and `APAPR`, sets `212` to `214`, tiles `6600` to `6739`) stay flat, open to vehicles, protected from hills, creeks, farms, rails, slopes, undergrowth, and low ground plants, and keep a continuous two-cell passable ring around every airfield while honoring map symmetry. The `[Airports]` keys `PerMap`, `Chance`, `MunicipalWeight`, `BushWeight`, and `ClosedWeight` default to `PerMap = 0` so theaters without the section generate unchanged maps.
