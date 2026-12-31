---
title: Add 4-pad GDI/Nod Heliports and multi-dock helipad support
category: feature
release: 26.12.20
targets:
- type: key
  id: NumberOfDocks
  effect: added
- type: key
  id: DockingOffset0
  effect: added
- type: key
  id: DockingOffset1
  effect: added
- type: key
  id: DockingOffset2
  effect: added
- type: key
  id: DockingOffset3
  effect: added
- type: key
  id: DockingOffset4
  effect: added
- type: key
  id: DockingOffset5
  effect: added
- type: key
  id: DockingOffset6
  effect: added
- type: key
  id: DockingOffset7
  effect: added
- type: system
  id: aircraft-operations
  effect: changed
---

Building types now accept `NumberOfDocks=` (up to 8) and `DockingOffset0=` through `DockingOffset7=` (lepton offsets from `Center_Coord()`), allowing a single helipad structure to host, spawn, and reload multiple aircraft simultaneously while contributing `NumberOfDocks` slots to the house aircraft build cap. Multi-dock settings reload from the active ruleset when a saved game is loaded. Under Definitive rules, GDI gains the buildable 4×4 `GAAIRC` (`GDI Heliport`) alongside `GAHPAD` and Nod gains `NAAIRC` (`Nod Heliport`) alongside `NAHPAD`, each with four simultaneous VTOL landing pads.
