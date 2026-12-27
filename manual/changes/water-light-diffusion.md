---
title: Localized sunlit and moonlit light diffusion on water
category: feature
release: 26.12.20
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

Water in the GPU world view now renders localized three-tier GGX light diffusion across fine shingled capillary ripples using a virtual telephoto view cone that tracks the sun and moon across the day and night clock. Bridge decks and cliff walls carve shadows cleanly through the sunlit water and caustics, planar shoreline reflections attenuate over peak sunlit glints, snow-theatre water uses a cooler winter rose-champagne palette at dawn and dusk, and overcast weather, rain, snow, and ion storms suppress the swath. It changes only what is drawn.
