---
title: Busy towns cost the processor less to draw
category: performance
release: 26.12.21
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

With a whole town in view the processor set the speed. The outline of a model's shadow, the state of a building and the painted panel of the radar are now worked out once and kept instead of anew for every picture, and the ground is prepared in smaller parts by more threads. What is drawn stays the same.
