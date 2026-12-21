---
title: Add dropship loadout start instruction and theme transition
category: feature
release: 26.12.18
targets:
- type: system
  id: starting-forces
  effect: changed
---

The dropship loadout screen queues `DSHPLOAD` (falling back to `MAPS` when unavailable), prints `PRESS SPACE TO LAUNCH` on full redraw, and stops the queued theme when leaving the screen.
