---
title: Ground mist banks render with smooth organic noise and dithered water edges
category: fix
release: 26.12.4
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view, low ground mist banks (`ground_mist`) now shape each wisp from rotated multi-octave smooth noise in isotropic world coordinates instead of unrotated stretched-quad noise, removing blocky grid facets. As each bank moves across plateaus and valleys, it updates its ground height smoothly, blends against nearby cliffs and elevated terrain with a soft multi-sample depth fade, and applies ordered dithering to the colour output so faint mist fading over dark water leaves no visible 8-bit contour steps. It changes only what is drawn; saves, replays, and network matches are unchanged.
