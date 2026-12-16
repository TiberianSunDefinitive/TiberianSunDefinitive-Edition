---
title: The random map generator tries fresh terrain when the starts do not fit, and veinhole maps follow their seed
category: fix
release: 26.12.17
targets:
- type: system
  id: map-generation
  effect: changed
---

About one symmetric seed in fifty laid out terrain on which no start layout fit, and all twenty start-placement attempts ran on that same terrain before the panel asked for another seed. The generator now lays the terrain out again, up to four more times, from seeds derived from the map's seed by fixed arithmetic, so every player builds the same map; only when all five terrains fail does the panel show the message as before. Seeds and settings that built a map before are built on their own terrain first and give the same map. World Domination Tour territories whose own seed placed no start for every side used to take a different seed; they now keep their seed and take one of these fresh terrains, so their battlefields change, also in a tour already under way.

The veins around a veinhole took the random part of their frames from the match's random numbers, so a temperate, desert or mutated map with veinhole monsters looked slightly different on each build of the same seed and settings. They now draw from a generator seeded from the map, so such maps are the same on every build; their vein frames differ from earlier builds. Veins placed or grown during a match still draw from the match's random numbers as before. Cached map previews are rebuilt once.
