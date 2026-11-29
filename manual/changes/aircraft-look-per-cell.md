---
title: Let aircraft reveal once per cell
category: feature
release: 0.2.1
targets:
- type: key
  id: AircraftLookPerCell
  effect: added
---

`[General] AircraftLookPerCell=yes` makes a flying aircraft reveal the map about once per
cell it crosses instead of once per second, and keeps the ground under flying aircraft clear
when the fog of war regrows. The default, `no`, keeps the original timing.
