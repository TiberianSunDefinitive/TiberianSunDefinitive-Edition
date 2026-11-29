---
title: Ground variation removes visible tile repetition
category: feature
release: 26.11.12
targets:
- type: key
  id: GroundVariation
  effect: added
---

In the GPU world view's true-colour look, open ground no longer reads as one repeated tile. Brightness, saturation and hue drift slowly over tens and hundreds of cells, with a strength per ground type that is gentler on snow. The drift is fixed to the map, so it does not move when you scroll or zoom.

The Ground variation row on the video options page, kept in `[Video] GroundVariation=` (default `yes`), turns the whole set off. It changes only what is drawn: maps, saves and the simulation are untouched.

Each ground type also gets a fine detail layer that is not aligned to the tile grid and never repeats, so tile edges and texture patterns stop lining up across a plain.

Plain tiles that come in several variants (clear, grass, rough, sand) are drawn with a hashed pick per cell instead of the original eight-cell scramble, so no two neighbouring cells draw the same variant and the pattern has no repeat distance. Slopes, cliffs, shores, roads and transition pieces keep their art, and the map data is not touched.

Sparse small details (pebbles, grass tufts, cracks, sand and snow drift lines) are scattered over open ground, a few per several cells, and fade out near roads, pavement, cliffs and structures.

Plain ground is slightly worn and greyer beside roads and pavement, and slightly darker and damper at the foot of a cliff.
