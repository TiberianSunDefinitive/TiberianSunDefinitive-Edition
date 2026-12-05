---
title: The veinhole's pit no longer looks darker than the veins round it
category: fix
release: 26.12.2
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

The veinhole's picture is painted ground with its west slope and far rim shaded much darker than the veins round it, so the
pit showed a dark patch that did not match the surrounding veins by day or night. In the GPU world view that painted shade is
now lifted to the brightness of the ground round it, while the throat round the monster stays dark, so the pit still reads as a
pit.
