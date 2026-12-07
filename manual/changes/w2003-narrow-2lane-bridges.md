---
title: Narrow 2-lane wood low bridges (NLOBRDG) and rural road map generator crossings
category: feature
release: 26.12.9
targets:
  - type: system
    id: map-generation
    effect: changed
  - type: key
    id: BridgeRepairHut
    effect: changed
---

Adds narrower 2-lane wood low bridges (`NLOBRDG01..28`, `NLOBRDGE1..4`) for Definitive maps and random map generation (`lowbridge.h`, `overlay.hh`, `YRPARITY.INI`, `mapgen.cpp`, `map.cpp`):

- **2-lane `NLOBRDG` art, rules, and engine parity**: registers the `NLOBRDG*` overlay set in `YRPARITY.INI` with `.TEM`/`.SNO` tiles in `PCACHE.MIX`, and abstracts 2-lane vs 3-lane span offsets, canonical anchor resolution, longitudinal damage/repair transitions, and `CABHUT` 5x5 detection in `LowBridge` (`lowbridge.h`, `overlay.hh`, `map.cpp`, `cell.cpp`, `ambience.cpp`, `combat.cpp`, `preview.cpp`, `techno.cpp`).
- **Map generator `DROADS` water crossings**: teaches the random map generator (`Bridge_Rural_Road_Water_Crossings`, `LowBridge::Plan_Narrow_Crossing`, `Stamp_Symmetric_Narrow_Bridges`) to span rural water gaps up to `12` cells wide with 2-lane `NLOBRDG` bridges, straight `DROADS` approach tiles, 1-cell lateral isolation, symmetry mirroring, and nearby `CABHUT` repair huts.
