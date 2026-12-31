---
title: Close straight cuts in the shores of random maps
category: fix
release: 26.12.21
targets:
- type: system
  id: map-generation
  effect: changed
---

Where two pieces of a shore did not belong together, a random map showed bare ground against open water along a straight line. The generator now checks every shore once the waters are laid and puts fitting pieces there. A map on which too many cuts are left is laid out again.
