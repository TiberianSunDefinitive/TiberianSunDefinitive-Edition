---
title: Burning trees catch fire progressively
category: feature
release: 26.12.0
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view a tree that catches fire now starts with one small flame where it was lit (the side facing the burning
neighbour or the blast, otherwise its foot) and the flames spread over its foliage until the tree is engulfed after about half
a minute. They die down in the reverse order as the fire burns out, and the fire's glow and light grow and fade with them.
The fire itself, its length and its damage are unchanged.
