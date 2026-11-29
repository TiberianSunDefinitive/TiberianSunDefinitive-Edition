---
title: Harvesters no longer wait for room in full silos
category: balance
release: 0.2.38
targets:
- type: system
  id: tiberium
  effect: changed
---

A harvester whose house has no storage room left now unloads its whole load at the refinery and
the part that does not fit is lost, as in the original game, then returns to harvesting. Before,
it left the dock with its load and waited in line beside the refinery until storage freed, which
left several harvesters standing in front of the bays. The Tiberium silo in `YRPARITY.INI` also
holds twice as much (`Storage=120`, stock 60).
