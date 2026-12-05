---
title: Vehicles chasing a moving target keep their speed
category: fix
release: 26.12.3
targets:
- type: system
  id: movement-and-terrain
  effect: changed
---

Under the Definitive rules a vehicle attacking a target that drives away heads for the target's own cell instead of
a spot at weapon range short of it, picks its new route from the cell it is entering so the track under way turns
onto it, and does not brake for its destination while the target is out of range. Before, it slowed for each stale
spot, stopped dead on a cell centre and started again from rest every few cells. A new destination given mid track
after a stop order also lifts the stop's crawl. It stops as before once the target is in range.
