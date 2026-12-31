---
title: Marching dashes glide at every zoom
category: fix
release: 26.12.21
targets:
- type: system
  id: action-lines
  effect: changed
- type: system
  id: waypoint-paths
  effect: changed
---

The dashes of waypoint paths, rally lines and dashed order lines move smoothly along the line with the clock. They went on by one whole world pixel at a time, a jump of up to four screen pixels with the camera zoomed in. Their length, spacing and speed are as before.
