---
title: Walls on ramps and rising walls are 3D models too
category: fix
release: 26.12.21
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

Walls and sandbags that stand on a ramp, or come out of the ground after they were placed, are now drawn as the same 3D models as those on level ground. On a ramp the model follows the slope; while it rises the ground cuts it off. Before this they were flat pictures. Walls on uneven corner slopes still are. It changes only what is drawn.
