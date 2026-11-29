---
title: Stop holds units in place instead of pausing their order
category: feature
release: 26.11.3
targets:
- type: command
  id: StopObject
  effect: changed
- type: key
  id: StopGuardsInPlace
  effect: added
credit: [ZivDero, dkeeton]
---

Under the Definitive rules, Stop puts every stopped vehicle and infantry unit except a harvester on guard where it stands. Before, a stopped unit only lost its destination and target and kept its order, so a unit on area guard walked back to its guard spot, a hunting unit found a new target, and a transport went on unloading. Harvesters and aircraft keep their order. `StopGuardsInPlace=no` in `[General]` restores the old behavior. This changes the simulation under the Definitive rules.

dkeeton is credited for the ts-patches change this follows.
