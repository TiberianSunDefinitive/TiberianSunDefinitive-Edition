---
title: Hover MLRS rockets render with shader exhaust and lingering smoke
category: feature
release: 26.12.4
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view, rockets fired by Hover MLRS (`HVR`) units replace the 2D `DRAGON` projectile sprite and `SMOKEY2` trailer animation with shader-rendered missiles, flickering supersonic exhaust cones, warm dynamic point lighting beneath the flight path, and curved volumetric smoke ribbons that rise, drift, and dissipate for roughly 1.45 seconds after impact. Simulation timing, projectile creation, saves, replays, and multiplayer checksums are unchanged.
