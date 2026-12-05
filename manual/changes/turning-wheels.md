---
title: Turning wheels on the Attack Buggy and the pickup truck
category: feature
release: 26.12.2
targets:
- type: key
  id: SmoothStructureAnims
  effect: changed
---

The Attack Buggy and the civilian pickup truck turn their wheels as they drive, backwards when they reverse. The turn follows the distance the vehicle is drawn to move, in sixteen steps per turn, from fifteen turned copies of each model (`BGGYWH01.VXL` to `BGGYWH15.VXL`, `PICKWH01.VXL` to `PICKWH15.VXL`) beside the stock one; the game itself, saves and online play are unchanged. It is a trial on two vehicles. `[Video] SmoothStructureAnims=` (the row "Smooth animation", default `yes`) turns it off with the other smoothing; the Classic look ignores it.
