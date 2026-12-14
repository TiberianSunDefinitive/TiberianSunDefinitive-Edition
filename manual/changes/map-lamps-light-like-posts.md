---
title: The map lamp's light fades out softly instead of ending in a hard circle
category: fix
release: 26.12.13
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view the light of the map lamp `TSTLAMP` (its alpha image `ALPHATST`, a flat disc with a hard rim laid over the picture) is now drawn as light. It keeps the disc's place, size, neutral colour and brightness at the centre, and fades out smoothly to nothing where the disc's rim was, with no line at any zoom. It brightens what it falls on by that surface's own colour, as the player-built light post's pools do: building walls take it by their facing, infantry and sprite units take it as one factor each, and vehicles lit per pixel take it at each of their pixels, instead of a single film over everything in the circle. By day it stays close to what the disc gave: the middle of the pool is about as bright, and the outer part, where the disc was evenly bright at noon, now falls off and is up to about a tenth dimmer. Any other brightening alpha image a map or mod uses is drawn the same way. The coloured map lamps (`INGRNLMP`, `INBLULMP`, `REDLAMP` and their kind) are drawn exactly as before. The classic renderer keeps the disc.
