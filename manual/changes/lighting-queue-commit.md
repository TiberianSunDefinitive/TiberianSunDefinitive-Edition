---
title: Drain deferred lighting from the view first
category: performance
release: 0.2.0
targets: []
---

Turning a light on or off rebuilds the cells it reaches on that call. A
caller may still queue the work; each logic tick then finishes up to 128
queued cells, the ones in the current view first, picks the drawer again at
commit so a light that has gone out is not written back, and leaves a cell
alone when the pick already matches. An immediate rebuild also drops those
cells from the queue. Unused tile drawers are examined eight at a time on a
tick interval.
