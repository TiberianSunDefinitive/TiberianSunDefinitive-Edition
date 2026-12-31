---
title: Add BC traffic signals, controlled crossings, and concrete barrier ends
category: feature
release: 26.12.20
targets:
- type: format
  id: theater-control
  effect: changed
- type: system
  id: map-generation
  effect: changed
- type: system
  id: gpu-world-view
  effect: changed
---

Pacific Northwest random maps can now place British Columbia intersection traffic lights in working, shorting, and dead states, alongside flashing-green pedestrian half-signals, overhead illuminated special crosswalks, Transport Canada railway grade-crossing gates, and sloped concrete Jersey barrier bullnose ends.

Crosswalk and grade-crossing road tiles (`PXWLK` and `PXNRW`, tile sets `210` and `211`) behave as drivable roads and protect adjacent road links from dead-end pruning. The `TrafficSignal` key on a terrain object drives junction and crosswalk light states from the match clock so signals stay in step with traffic and keep their phase after loading a save, while standalone, shorting, and railway crossing-gate animations step from the render clock without affecting simulation determinism or save checksums. Railway crossings suppress the legacy floating beacon glow boxes when physical `PNWXNG` crossing masts stand nearby.
