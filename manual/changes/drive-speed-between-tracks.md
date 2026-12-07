---
title: Vehicles keep their speed between cells, and Buggy car turning is a Developer demo
category: fix
release: 26.12.9
targets:
- type: system
  id: movement-and-terrain
  effect: changed
- type: key
  id: WheeledCarTurn
  effect: changed
---

Fixes a 26.12.7 regression in which `Drive` vehicles stalled, crawled, or stopped mid-move, and often needed a second order to move. A vehicle starting a new cell from rest or between tracks kept a stale target speed, usually zero after its last stop, and slowed toward it. `WheeledCarTurn` now defaults to `no` and only applies in Developer mode.

A vehicle whose two-cell curve was blocked on its second cell no longer keeps that curve's track number after it stops.
