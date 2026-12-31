---
title: No lamp or glow is taken from an 8-bit picture
category: fix
release: 26.12.21
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

Lamps, flares and light on the ground were partly guessed from bright pixels of the original 8-bit pictures, which put coloured spots where no lamp is. That guess is gone. Light comes from lamps placed by hand, from the lights of the 3D models, from the light posts of a map and from the true-colour pictures.

Two things without any of these no longer throw light: the deployed Limpet Mine and the Nod laser fence.
