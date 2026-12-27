---
title: Add 4-pad GDI/Nod Heliports and multi-dock helipad support
category: feature
release: 26.12.20
targets:
- type: system
  id: aircraft-operations
  effect: changed
---

Building types now accept `NumberOfDocks=` (up to 8) and `DockingOffset0=` through `DockingOffset7=` (lepton offsets from `Center_Coord()`), allowing a single helipad structure to host, spawn, and reload multiple aircraft simultaneously while contributing `NumberOfDocks` slots to the house aircraft build cap. Multi-dock settings reload from the active ruleset on save load and restore occupied pad slots from active aircraft radio contacts without changing the save format. Under Definitive rules, GDI gains the buildable 4×4 `GAAIRC` (`GDI Heliport`) alongside `GAHPAD` and Nod gains `NAAIRC` (`Nod Heliport`) alongside `NAHPAD`, each with four simultaneous VTOL landing pads.
